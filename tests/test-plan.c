/* test-plan.c
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Plans are asserted without running a real compiler. A fake
 * pkg-config is a script in the temp project.
 */

#include "wasm-glib.h"
#include "wg-test-util.h"

#include <string.h>

typedef struct {
	gchar *dir;
} PlanFixture;

static void
plan_setup(
	PlanFixture *fixture,
	gconstpointer user_data
){
	g_autoptr(GError) error = NULL;
	g_autofree gchar *src = NULL;
	g_autofree gchar *main_path = NULL;

	(void)user_data;
	fixture->dir = g_dir_make_tmp("wg-plan-XXXXXX", &error);
	g_assert_no_error(error);
	src = g_build_filename(fixture->dir, "src", NULL);
	g_assert_cmpint(g_mkdir_with_parents(src, 0700), ==, 0);
	main_path = g_build_filename(fixture->dir, "src", "main.c", NULL);
	g_assert_true(g_file_set_contents(main_path,
		"int main(void){return 0;}\n", -1, &error));
	g_assert_no_error(error);
}

static void
plan_teardown(
	PlanFixture *fixture,
	gconstpointer user_data
){
	(void)user_data;
	if (fixture->dir != NULL)
		wg_test_rm_rf(fixture->dir);
	g_free(fixture->dir);
}

static WgPlan *
plan_text(
	PlanFixture *fixture,
	const gchar *yaml,
	GError **error
){
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(WgBuilder) builder = NULL;
	gchar *main_path;

	/* Setup already wrote this. Rewrite it so each plan starts from the same file. */
	main_path = g_build_filename(fixture->dir, "src", "main.c", NULL);
	g_file_set_contents(main_path, "int main(void){return 0;}\n", -1, NULL);
	g_free(main_path);

	spec = wg_spec_load_data(yaml, -1, error);
	if (spec == NULL)
		return NULL;

	builder = wg_builder_new(spec, fixture->dir);
	return wg_builder_plan(builder, error);
}

static void
test_plan_wasi(
	PlanFixture *fixture,
	gconstpointer user_data
){
	g_autoptr(WgPlan) plan = NULL;
	g_autoptr(GError) error = NULL;
	WgCommand *compile;
	WgCommand *link;
	const gchar *yaml =
		"name: hello\n"
		"runtime: wasi\n"
		"cflags: [-std=gnu89]\n"
		"includes: [include]\n"
		"toolchain:\n"
		"  sysroot: /usr/wasm32-wasi\n"
		"targets:\n"
		"  - name: hello\n"
		"    sources: [src/main.c]\n"
		"    libs: [m]\n"
		"    exports: [hello_export]\n";

	(void)user_data;
	plan = plan_text(fixture, yaml, &error);
	g_assert_no_error(error);
	g_assert_nonnull(plan);
	g_assert_cmpuint(wg_plan_get_n_commands(plan), ==, 2);
	g_assert_cmpuint(wg_plan_get_n_outputs(plan), ==, 1);
	g_assert_true(g_str_has_suffix(wg_plan_get_output(plan, 0), "/hello.wasm"));

	compile = wg_test_find_command(plan, "compile ");
	link = wg_test_find_command(plan, "link ");
	g_assert_nonnull(compile);
	g_assert_nonnull(link);
	g_assert_true(wg_test_argv_has(compile, "clang"));
	g_assert_true(wg_test_argv_has(compile, "--target=wasm32-wasi"));
	g_assert_true(wg_test_argv_has(compile, "--sysroot=/usr/wasm32-wasi"));
	g_assert_true(wg_test_argv_has(compile, "-std=gnu89"));
	g_assert_true(wg_test_argv_has(compile, "-c"));
	g_assert_true(wg_test_argv_has(compile, "-I"));
	g_assert_true(g_str_has_suffix(
		wg_command_get_argv(compile)[g_strv_length((gchar **)wg_command_get_argv(compile)) - 1],
		"/src/main.c"));
	g_assert_true(wg_test_argv_has(link, "-nodefaultlibs"));
	g_assert_true(wg_test_argv_has(link, "-lm"));
	g_assert_true(wg_test_argv_has(link, "-Wl,--export=hello_export"));
	g_assert_false(wg_test_argv_has(link, "-mexec-model=reactor"));
	g_assert_false(wg_test_argv_has(compile, "-nodefaultlibs"));
	g_assert_false(wg_test_argv_has(compile, "-lc"));
	{
		const gchar * const *link_argv;
		guint n;

		link_argv = wg_command_get_argv(link);
		n = g_strv_length((gchar **)link_argv);
		g_assert_cmpuint(n, >, 0);
		g_assert_cmpstr(link_argv[n - 1], ==, "-lc");
	}
}

static void
test_plan_emscripten_library(
	PlanFixture *fixture,
	gconstpointer user_data
){
	g_autoptr(WgPlan) plan = NULL;
	g_autoptr(GError) error = NULL;
	WgCommand *link;
	const gchar *yaml =
		"name: app\n"
		"runtime: emscripten\n"
		"targets:\n"
		"  - name: app\n"
		"    kind: library\n"
		"    sources: [src/main.c]\n"
		"    exports: [main, wg_start]\n";

	(void)user_data;
	plan = plan_text(fixture, yaml, &error);
	g_assert_no_error(error);
	link = wg_test_find_command(plan, "link ");
	g_assert_true(wg_test_argv_has(link, "emcc"));
	g_assert_false(wg_test_argv_has(link, "--target=wasm32-wasi"));
	g_assert_false(wg_test_argv_has(link, "-nodefaultlibs"));
	g_assert_false(wg_test_argv_has(link, "-lc"));
	g_assert_true(wg_test_argv_has(link, "-sSIDE_MODULE=1"));
	g_assert_true(wg_test_argv_has(link, "-sEXPORTED_FUNCTIONS=[_main,_wg_start]"));
	g_assert_true(g_str_has_suffix(wg_plan_get_output(plan, 0), "/app.js"));
}

/*
 * A one-target output.module of hello.html is the link -o. emcc, not
 * gwasm, writes the shell when that path ends in .html. The default
 * with no module stays .js, which /plan/emscripten-library already checks.
 */
static void
test_plan_emscripten_html(
	PlanFixture *fixture,
	gconstpointer user_data
){
	g_autoptr(WgPlan) plan = NULL;
	g_autoptr(GError) error = NULL;
	WgCommand *link;
	const gchar * const *link_argv;
	guint n;
	guint i;
	gboolean saw_html;
	const gchar *yaml =
		"name: browser\n"
		"runtime: emscripten\n"
		"output:\n"
		"  module: hello.html\n"
		"targets:\n"
		"  - name: hello\n"
		"    sources: [src/main.c]\n";

	(void)user_data;
	plan = plan_text(fixture, yaml, &error);
	g_assert_no_error(error);
	g_assert_true(g_str_has_suffix(wg_plan_get_output(plan, 0), "/hello.html"));
	link = wg_test_find_command(plan, "link ");
	g_assert_nonnull(link);
	g_assert_true(wg_test_argv_has(link, "emcc"));
	g_assert_false(wg_test_argv_has(link, "--target=wasm32-wasi"));
	g_assert_false(wg_test_argv_has(link, "-nodefaultlibs"));
	g_assert_false(wg_test_argv_has(link, "-lc"));
	link_argv = wg_command_get_argv(link);
	n = g_strv_length((gchar **)link_argv);
	saw_html = FALSE;
	for (i = 0; i + 1 < n; i++)
	{
		if (g_strcmp0(link_argv[i], "-o") == 0 &&
			g_str_has_suffix(link_argv[i + 1], "/hello.html"))
			saw_html = TRUE;
	}
	g_assert_true(saw_html);
}

static void
test_plan_two_targets(
	PlanFixture *fixture,
	gconstpointer user_data
){
	g_autoptr(WgPlan) plan = NULL;
	g_autoptr(GError) error = NULL;
	gchar *other;
	const gchar *yaml =
		"name: multi\n"
		"targets:\n"
		"  - name: one\n"
		"    sources: [src/main.c]\n"
		"  - name: two\n"
		"    kind: library\n"
		"    sources: [src/main.c]\n";

	(void)user_data;
	other = g_build_filename(fixture->dir, "src", "main.c", NULL);
	g_assert_true(g_file_test(other, G_FILE_TEST_IS_REGULAR));
	g_free(other);

	plan = plan_text(fixture, yaml, &error);
	g_assert_no_error(error);
	g_assert_cmpuint(wg_plan_get_n_outputs(plan), ==, 2);
	g_assert_cmpuint(wg_plan_get_n_commands(plan), ==, 4);
	g_assert_true(g_str_has_suffix(wg_plan_get_output(plan, 0), "/one.wasm"));
	g_assert_true(g_str_has_suffix(wg_plan_get_output(plan, 1), "/two.wasm"));

	{
		guint i;
		gboolean saw_reactor;

		saw_reactor = FALSE;
		for (i = 0; i < wg_plan_get_n_commands(plan); i++)
		{
			if (wg_test_argv_has(wg_plan_get_command(plan, i),
				"-mexec-model=reactor"))
				saw_reactor = TRUE;
		}
		g_assert_true(saw_reactor);
	}
}

static void
test_plan_missing_source(
	PlanFixture *fixture,
	gconstpointer user_data
){
	g_autoptr(WgPlan) plan = NULL;
	g_autoptr(GError) error = NULL;
	const gchar *yaml =
		"name: hello\n"
		"targets:\n"
		"  - name: hello\n"
		"    sources: [src/missing.c]\n";

	(void)user_data;
	plan = plan_text(fixture, yaml, &error);
	g_assert_null(plan);
	g_assert_error(error, WG_ERROR, WG_ERROR_IO);
}

static void
test_plan_pkg_config(
	PlanFixture *fixture,
	gconstpointer user_data
){
	g_autoptr(WgPlan) plan = NULL;
	g_autoptr(GError) error = NULL;
	g_autofree gchar *script = NULL;
	WgCommand *compile;
	WgCommand *link;
	const gchar *yaml =
		"name: hello\n"
		"packages: [fake-1.0]\n"
		"toolchain:\n"
		"  pkg-config: tools/pkg-config\n"
		"targets:\n"
		"  - name: hello\n"
		"    sources: [src/main.c]\n";
	const gchar *body =
		"#!/bin/bash\n"
		"if [[ \"$1\" == \"--cflags\" ]]; then\n"
		"    echo '-I/opt/fake/include'\n"
		"    exit 0\n"
		"fi\n"
		"if [[ \"$1\" == \"--libs\" ]]; then\n"
		"    echo '-L/opt/fake/lib -lfake'\n"
		"    exit 0\n"
		"fi\n"
		"echo 'unexpected' >&2\n"
		"exit 1\n";

	g_autofree gchar *tools = NULL;

	(void)user_data;
	tools = g_build_filename(fixture->dir, "tools", NULL);
	script = g_build_filename(fixture->dir, "tools", "pkg-config", NULL);
	g_assert_cmpint(g_mkdir_with_parents(tools, 0700), ==, 0);
	g_assert_true(wg_test_write_executable(script, body, &error));
	g_assert_no_error(error);

	plan = plan_text(fixture, yaml, &error);
	g_assert_no_error(error);
	compile = wg_test_find_command(plan, "compile ");
	link = wg_test_find_command(plan, "link ");
	g_assert_true(wg_test_argv_has(compile, "-I/opt/fake/include"));
	g_assert_true(wg_test_argv_has(link, "-lfake"));
	g_assert_true(wg_test_argv_has(link, "-L/opt/fake/lib"));
}

static void
test_plan_pkg_config_fails(
	PlanFixture *fixture,
	gconstpointer user_data
){
	g_autoptr(WgPlan) plan = NULL;
	g_autoptr(GError) error = NULL;
	g_autofree gchar *script = NULL;
	const gchar *yaml =
		"name: hello\n"
		"packages: [missing]\n"
		"toolchain:\n"
		"  pkg-config: tools/pkg-config\n"
		"targets:\n"
		"  - name: hello\n"
		"    sources: [src/main.c]\n";
	const gchar *body =
		"#!/bin/bash\n"
		"echo 'Package missing was not found' >&2\n"
		"exit 1\n";

	g_autofree gchar *tools = NULL;

	(void)user_data;
	tools = g_build_filename(fixture->dir, "tools", NULL);
	script = g_build_filename(fixture->dir, "tools", "pkg-config", NULL);
	g_mkdir_with_parents(tools, 0700);
	g_assert_true(wg_test_write_executable(script, body, &error));

	plan = plan_text(fixture, yaml, &error);
	g_assert_null(plan);
	g_assert_error(error, WG_ERROR, WG_ERROR_TOOLCHAIN);
	g_assert_nonnull(strstr(error->message, "missing"));
}

/* A relative pkg-config-path is from the spec directory, not the cwd. */
static void
test_plan_pkg_config_path(
	PlanFixture *fixture,
	gconstpointer user_data
){
	g_autoptr(WgPlan) plan = NULL;
	g_autoptr(GError) error = NULL;
	g_autofree gchar *tools = NULL;
	g_autofree gchar *script = NULL;
	g_autofree gchar *pc = NULL;
	g_autofree gchar *flag = NULL;
	WgCommand *compile;
	const gchar *yaml =
		"name: hello\n"
		"packages: [fake-1.0]\n"
		"toolchain:\n"
		"  pkg-config: tools/pkg-config\n"
		"  pkg-config-path: pc\n"
		"targets:\n"
		"  - name: hello\n"
		"    sources: [src/main.c]\n";
	const gchar *body =
		"#!/bin/bash\n"
		"if [[ \"$1\" == \"--cflags\" ]]; then\n"
		"    echo \"-I${PKG_CONFIG_PATH}\"\n"
		"    exit 0\n"
		"fi\n"
		"if [[ \"$1\" == \"--libs\" ]]; then\n"
		"    echo '-lfake'\n"
		"    exit 0\n"
		"fi\n"
		"exit 1\n";

	(void)user_data;
	tools = g_build_filename(fixture->dir, "tools", NULL);
	script = g_build_filename(fixture->dir, "tools", "pkg-config", NULL);
	pc = g_build_filename(fixture->dir, "pc", NULL);
	flag = g_strdup_printf("-I%s", pc);
	g_assert_cmpint(g_mkdir_with_parents(tools, 0700), ==, 0);
	g_assert_true(wg_test_write_executable(script, body, &error));
	g_assert_no_error(error);

	plan = plan_text(fixture, yaml, &error);
	g_assert_no_error(error);
	compile = wg_test_find_command(plan, "compile ");
	g_assert_true(wg_test_argv_has(compile, flag));
}

static void
test_plan_example(void)
{
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(WgBuilder) builder = NULL;
	g_autoptr(WgPlan) plan = NULL;
	g_autoptr(GError) error = NULL;
	g_autofree gchar *spec_path = NULL;
	g_autofree gchar *project_dir = NULL;
	g_autofree gchar *yaml = NULL;

	spec_path = g_build_filename(WG_SOURCE_DIR, "examples", "hello",
		"wasm-spec.yaml", NULL);
	project_dir = g_path_get_dirname(spec_path);
	spec = wg_spec_load_file(spec_path, &error);
	g_assert_no_error(error);
	g_assert_cmpint(wg_spec_get_runtime(spec), ==, WG_RUNTIME_EMSCRIPTEN);
	builder = wg_builder_new(spec, project_dir);
	plan = wg_builder_plan(builder, &error);
	g_assert_no_error(error);
	g_assert_true(g_str_has_suffix(wg_plan_get_output(plan, 0), "/hello.html"));
	g_assert_true(wg_test_argv_has(
		wg_test_find_command(plan, "compile "), "-std=gnu89"));
	g_assert_true(wg_test_argv_has(
		wg_test_find_command(plan, "link "), "emcc"));
	g_assert_true(wg_test_argv_has(
		wg_test_find_command(plan, "link "), "-sSINGLE_FILE=1"));
	yaml = wg_plan_to_yaml(plan);
	g_assert_nonnull(strstr(yaml, "hello.html"));
	g_assert_nonnull(strstr(yaml, "compile src/main.c"));
}

static void
test_plan_example_wasi(void)
{
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(WgBuilder) builder = NULL;
	g_autoptr(WgPlan) plan = NULL;
	g_autoptr(GError) error = NULL;
	g_autofree gchar *spec_path = NULL;
	g_autofree gchar *project_dir = NULL;
	g_autofree gchar *yaml = NULL;

	spec_path = g_build_filename(WG_SOURCE_DIR, "examples", "hello",
		"wasi-spec.yaml", NULL);
	project_dir = g_path_get_dirname(spec_path);
	spec = wg_spec_load_file(spec_path, &error);
	g_assert_no_error(error);
	g_assert_cmpint(wg_spec_get_runtime(spec), ==, WG_RUNTIME_WASI);
	builder = wg_builder_new(spec, project_dir);
	plan = wg_builder_plan(builder, &error);
	g_assert_no_error(error);
	g_assert_true(g_str_has_suffix(wg_plan_get_output(plan, 0), "/hello.wasm"));
	g_assert_true(wg_test_argv_has(
		wg_test_find_command(plan, "link "), "-nodefaultlibs"));
	yaml = wg_plan_to_yaml(plan);
	g_assert_nonnull(strstr(yaml, "hello.wasm"));
	g_assert_nonnull(strstr(yaml, "compile src/main.c"));
}

static void
test_plan_example_browser(void)
{
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(WgBuilder) builder = NULL;
	g_autoptr(WgPlan) plan = NULL;
	g_autoptr(GError) error = NULL;
	g_autofree gchar *spec_path = NULL;
	g_autofree gchar *project_dir = NULL;
	WgCommand *link;

	spec_path = g_build_filename(WG_SOURCE_DIR, "examples", "hello",
		"wasm-spec.yaml", NULL);
	project_dir = g_path_get_dirname(spec_path);
	spec = wg_spec_load_file(spec_path, &error);
	g_assert_no_error(error);
	g_assert_cmpint(wg_spec_get_runtime(spec), ==, WG_RUNTIME_EMSCRIPTEN);
	builder = wg_builder_new(spec, project_dir);
	plan = wg_builder_plan(builder, &error);
	g_assert_no_error(error);
	g_assert_true(g_str_has_suffix(wg_plan_get_output(plan, 0), "/hello.html"));
	link = wg_test_find_command(plan, "link ");
	g_assert_true(wg_test_argv_has(link, "emcc"));
	g_assert_false(wg_test_argv_has(link, "-nodefaultlibs"));
}

int
main(
	int   argc,
	char **argv
){
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);

	g_test_add("/plan/wasi", PlanFixture, NULL, plan_setup, test_plan_wasi, plan_teardown);
	g_test_add("/plan/emscripten-library", PlanFixture, NULL,
		plan_setup, test_plan_emscripten_library, plan_teardown);
	g_test_add("/plan/emscripten-html", PlanFixture, NULL,
		plan_setup, test_plan_emscripten_html, plan_teardown);
	g_test_add("/plan/two-targets", PlanFixture, NULL,
		plan_setup, test_plan_two_targets, plan_teardown);
	g_test_add("/plan/missing-source", PlanFixture, NULL,
		plan_setup, test_plan_missing_source, plan_teardown);
	g_test_add("/plan/pkg-config", PlanFixture, NULL,
		plan_setup, test_plan_pkg_config, plan_teardown);
	g_test_add("/plan/pkg-config-fails", PlanFixture, NULL,
		plan_setup, test_plan_pkg_config_fails, plan_teardown);
	g_test_add("/plan/pkg-config-path", PlanFixture, NULL,
		plan_setup, test_plan_pkg_config_path, plan_teardown);
	g_test_add_func("/plan/example", test_plan_example);
	g_test_add_func("/plan/example-wasi", test_plan_example_wasi);
	g_test_add_func("/plan/example-browser", test_plan_example_browser);

	return g_test_run();
}
