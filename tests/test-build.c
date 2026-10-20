/* test-build.c
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * The compiler is a script. Nothing here calls clang.
 */

#include "wasm-glib.h"
#include "wg-test-util.h"

#include <string.h>

static const gchar fake_cc[] =
	"#!/bin/bash\n"
	"out=\"\"\n"
	"prev=\"\"\n"
	"for arg in \"$@\"; do\n"
	"    if [[ \"${prev}\" == \"-o\" ]]; then\n"
	"        out=\"${arg}\"\n"
	"    fi\n"
	"    prev=\"${arg}\"\n"
	"done\n"
	"if [[ -z \"${out}\" ]]; then\n"
	"    echo 'fake-cc: missing -o' >&2\n"
	"    exit 2\n"
	"fi\n"
	"mkdir -p \"$(dirname \"${out}\")\"\n"
	"printf 'wasm-module\\n' > \"${out}\"\n"
	"exit 0\n";

static const gchar failing_cc[] =
	"#!/bin/bash\n"
	"echo 'fake-cc: boom' >&2\n"
	"exit 1\n";

static gchar *
make_project(
	const gchar *cc_body,
	gchar **cc_path,
	GError **error
){
	gchar *dir;
	gchar *src;
	gchar *main_path;
	gchar *tools;
	gchar *script;

	dir = g_dir_make_tmp("wg-build-XXXXXX", error);
	if (dir == NULL)
		return NULL;

	src = g_build_filename(dir, "src", NULL);
	if (g_mkdir_with_parents(src, 0700) != 0)
	{
		g_set_error(error, WG_ERROR, WG_ERROR_IO, "cannot mkdir src");
		g_free(src);
		wg_test_rm_rf(dir);
		g_free(dir);
		return NULL;
	}
	g_free(src);

	main_path = g_build_filename(dir, "src", "main.c", NULL);
	if (!g_file_set_contents(main_path, "int main(void){return 0;}\n", -1, error))
	{
		g_free(main_path);
		wg_test_rm_rf(dir);
		g_free(dir);
		return NULL;
	}
	g_free(main_path);

	tools = g_build_filename(dir, "tools", NULL);
	g_mkdir_with_parents(tools, 0700);
	g_free(tools);

	script = g_build_filename(dir, "tools", "cc", NULL);
	if (!wg_test_write_executable(script, cc_body, error))
	{
		g_free(script);
		wg_test_rm_rf(dir);
		g_free(dir);
		return NULL;
	}

	*cc_path = script;
	return dir;
}

static WgBuildResult *
build_with(
	const gchar *dir,
	const gchar *cc_path,
	GError **error
){
	gchar *yaml;
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(WgBuilder) builder = NULL;

	yaml = g_strdup_printf(
		"name: hello\n"
		"toolchain:\n"
		"  cc: %s\n"
		"targets:\n"
		"  - name: hello\n"
		"    sources: [src/main.c]\n",
		cc_path);
	spec = wg_spec_load_data(yaml, -1, error);
	g_free(yaml);
	if (spec == NULL)
		return NULL;

	builder = wg_builder_new(spec, dir);
	return wg_builder_build(builder, error);
}

static void
test_build_fake_cc(void)
{
	g_autoptr(GError) error = NULL;
	g_autoptr(WgBuildResult) result = NULL;
	g_autofree gchar *cc_path = NULL;
	g_autofree gchar *dir = NULL;
	gchar *contents;
	gsize length;

	dir = make_project(fake_cc, &cc_path, &error);
	g_assert_no_error(error);
	result = build_with(dir, "tools/cc", &error);
	g_assert_no_error(error);
	g_assert_nonnull(result);
	g_assert_cmpuint(wg_build_result_get_n_outputs(result), ==, 1);
	g_assert_true(g_file_test(wg_build_result_get_output(result, 0),
		G_FILE_TEST_IS_REGULAR));
	g_assert_true(g_file_get_contents(
		wg_build_result_get_output(result, 0), &contents, &length, &error));
	g_assert_cmpstr(contents, ==, "wasm-module\n");
	g_free(contents);
	g_assert_nonnull(strstr(wg_build_result_get_log(result), "tools/cc"));
	wg_test_rm_rf(dir);
}

static void
test_build_compiler_fails(void)
{
	g_autoptr(GError) error = NULL;
	g_autoptr(WgBuildResult) result = NULL;
	g_autofree gchar *cc_path = NULL;
	g_autofree gchar *dir = NULL;

	dir = make_project(failing_cc, &cc_path, &error);
	g_assert_no_error(error);
	result = build_with(dir, "tools/cc", &error);
	g_assert_null(result);
	g_assert_error(error, WG_ERROR, WG_ERROR_COMPILE);
	g_assert_nonnull(strstr(error->message, "boom"));
	wg_test_rm_rf(dir);
}

static void
test_build_compiler_missing(void)
{
	g_autoptr(GError) error = NULL;
	g_autoptr(WgBuildResult) result = NULL;
	g_autofree gchar *cc_path = NULL;
	g_autofree gchar *dir = NULL;

	dir = make_project(fake_cc, &cc_path, &error);
	g_assert_no_error(error);
	result = build_with(dir, "tools/not-the-cc", &error);
	g_assert_null(result);
	g_assert_error(error, WG_ERROR, WG_ERROR_TOOLCHAIN);
	wg_test_rm_rf(dir);
}

static void
test_build_plan_does_not_need_compiler(void)
{
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(WgBuilder) builder = NULL;
	g_autoptr(WgPlan) plan = NULL;
	g_autoptr(GError) error = NULL;
	g_autofree gchar *dir = NULL;
	g_autofree gchar *main_path = NULL;
	const gchar *yaml =
		"name: hello\n"
		"toolchain:\n"
		"  cc: /no/such/clang\n"
		"targets:\n"
		"  - name: hello\n"
		"    sources: [src/main.c]\n";

	g_autofree gchar *src = NULL;

	dir = g_dir_make_tmp("wg-plan-missing-cc-XXXXXX", &error);
	g_assert_no_error(error);
	src = g_build_filename(dir, "src", NULL);
	g_mkdir_with_parents(src, 0700);
	main_path = g_build_filename(dir, "src", "main.c", NULL);
	g_file_set_contents(main_path, "int main(void){return 0;}\n", -1, &error);
	g_assert_no_error(error);

	spec = wg_spec_load_data(yaml, -1, &error);
	g_assert_no_error(error);
	builder = wg_builder_new(spec, dir);
	plan = wg_builder_plan(builder, &error);
	g_assert_no_error(error);
	g_assert_true(wg_test_argv_has(
		wg_plan_get_command(plan, 0), "/no/such/clang"));
	wg_test_rm_rf(dir);
}

int
main(
	int   argc,
	char **argv
){
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);

	g_test_add_func("/build/fake-cc", test_build_fake_cc);
	g_test_add_func("/build/compiler-fails", test_build_compiler_fails);
	g_test_add_func("/build/compiler-missing", test_build_compiler_missing);
	g_test_add_func("/build/plan-without-compiler", test_build_plan_does_not_need_compiler);

	return g_test_run();
}
