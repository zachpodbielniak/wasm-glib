/* test-spec.c
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Structural spec tests. These do not touch a compiler.
 */

#include "wasm-glib.h"

#include <string.h>

static const gchar valid_spec[] =
	"name: demo\n"
	"version: \"1.2.3\"\n"
	"runtime: emscripten\n"
	"cflags:\n"
	"  - -O2\n"
	"includes:\n"
	"  - include\n"
	"output:\n"
	"  directory: out\n"
	"  module: demo.html\n"
	"toolchain:\n"
	"  cc: emcc\n"
	"  sysroot: /opt/em\n"
	"targets:\n"
	"  - name: demo\n"
	"    kind: library\n"
	"    sources:\n"
	"      - src/demo.c\n"
	"    exports:\n"
	"      - demo_init\n"
	"    libs:\n"
	"      - m\n";

static void
test_spec_valid(void)
{
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(GError) error = NULL;
	WgTarget *target;

	spec = wg_spec_load_data(valid_spec, -1, &error);
	g_assert_no_error(error);
	g_assert_nonnull(spec);
	g_assert_cmpstr(wg_spec_get_name(spec), ==, "demo");
	g_assert_cmpstr(wg_spec_get_version(spec), ==, "1.2.3");
	g_assert_cmpint(wg_spec_get_runtime(spec), ==, WG_RUNTIME_EMSCRIPTEN);
	g_assert_cmpstr(wg_spec_get_output_directory(spec), ==, "out");
	g_assert_cmpstr(wg_spec_get_module(spec), ==, "demo.html");
	g_assert_cmpstr(wg_spec_get_cflags(spec)[0], ==, "-O2");
	g_assert_cmpstr(wg_spec_get_includes(spec)[0], ==, "include");
	g_assert_cmpstr(wg_toolchain_get_cc(wg_spec_get_toolchain(spec)), ==, "emcc");
	g_assert_cmpstr(wg_toolchain_get_sysroot(wg_spec_get_toolchain(spec)), ==, "/opt/em");
	g_assert_cmpuint(wg_spec_get_n_targets(spec), ==, 1);

	target = wg_spec_get_target(spec, 0);
	g_assert_cmpstr(wg_target_get_name(target), ==, "demo");
	g_assert_cmpint(wg_target_get_kind(target), ==, WG_TARGET_KIND_LIBRARY);
	g_assert_cmpstr(wg_target_get_sources(target)[0], ==, "src/demo.c");
	g_assert_cmpstr(wg_target_get_exports(target)[0], ==, "demo_init");
	g_assert_cmpstr(wg_target_get_libs(target)[0], ==, "m");
	g_assert_null(wg_spec_get_target(spec, 1));
}

static void
test_spec_defaults(void)
{
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(GError) error = NULL;
	const gchar *text =
		"name: demo\n"
		"targets:\n"
		"  - name: demo\n"
		"    sources:\n"
		"      - src/demo.c\n";

	spec = wg_spec_load_data(text, -1, &error);
	g_assert_no_error(error);
	g_assert_cmpint(wg_spec_get_runtime(spec), ==, WG_RUNTIME_WASI);
	g_assert_cmpstr(wg_spec_get_version(spec), ==, "0.0.0");
	g_assert_cmpstr(wg_spec_get_output_directory(spec), ==, "build/wasm");
	g_assert_null(wg_spec_get_module(spec));
	g_assert_cmpint(wg_target_get_kind(wg_spec_get_target(spec, 0)),
		==, WG_TARGET_KIND_EXECUTABLE);
	g_assert_cmpstr(wg_enum_to_nick(WG_TYPE_RUNTIME, WG_RUNTIME_WASI), ==, "wasi");
}

static void
test_spec_unknown_key(void)
{
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(GError) error = NULL;
	const gchar *text =
		"name: demo\n"
		"tragets: []\n"
		"targets:\n"
		"  - name: demo\n"
		"    sources: [src/demo.c]\n";

	spec = wg_spec_load_data(text, -1, &error);
	g_assert_null(spec);
	g_assert_error(error, WG_ERROR, WG_ERROR_SPEC);
	g_assert_nonnull(strstr(error->message, "tragets"));
}

static void
test_spec_sources_not_sequence(void)
{
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(GError) error = NULL;
	const gchar *text =
		"name: demo\n"
		"targets:\n"
		"  - name: demo\n"
		"    sources: src/demo.c\n";

	spec = wg_spec_load_data(text, -1, &error);
	g_assert_null(spec);
	g_assert_error(error, WG_ERROR, WG_ERROR_SPEC);
	g_assert_nonnull(strstr(error->message, "sources"));
}

static void
test_spec_missing_name(void)
{
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(GError) error = NULL;

	spec = wg_spec_load_data("targets: []\n", -1, &error);
	g_assert_null(spec);
	g_assert_error(error, WG_ERROR, WG_ERROR_SPEC);
}

static void
test_spec_empty_targets(void)
{
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(GError) error = NULL;

	spec = wg_spec_load_data("name: demo\ntargets: []\n", -1, &error);
	g_assert_null(spec);
	g_assert_error(error, WG_ERROR, WG_ERROR_SPEC);
	g_assert_nonnull(strstr(error->message, "targets"));
}

static void
test_spec_duplicate_target(void)
{
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(GError) error = NULL;
	const gchar *text =
		"name: demo\n"
		"targets:\n"
		"  - name: demo\n"
		"    sources: [a.c]\n"
		"  - name: demo\n"
		"    sources: [b.c]\n";

	spec = wg_spec_load_data(text, -1, &error);
	g_assert_null(spec);
	g_assert_nonnull(strstr(error->message, "duplicate"));
}

static void
test_spec_bad_runtime(void)
{
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(GError) error = NULL;
	const gchar *text =
		"name: demo\n"
		"runtime: browser\n"
		"targets:\n"
		"  - name: demo\n"
		"    sources: [a.c]\n";

	spec = wg_spec_load_data(text, -1, &error);
	g_assert_null(spec);
	g_assert_nonnull(strstr(error->message, "browser"));
}

static void
test_spec_not_a_mapping(void)
{
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(GError) error = NULL;

	spec = wg_spec_load_data("- just\n- a\n- list\n", -1, &error);
	g_assert_null(spec);
	g_assert_error(error, WG_ERROR, WG_ERROR_SPEC);
}

static void
test_spec_setters(void)
{
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(WgTarget) target = NULL;
	g_autoptr(GError) error = NULL;
	const gchar *sources[] = { "src/main.c", NULL };

	spec = wg_spec_new();
	wg_spec_set_name(spec, "from-c");
	target = wg_target_new();
	wg_target_set_name(target, "from-c");
	wg_target_set_sources(target, sources);
	wg_spec_add_target(spec, target);

	g_assert_true(wg_spec_validate(spec, &error));
	g_assert_no_error(error);
	g_assert_cmpuint(wg_spec_get_n_targets(spec), ==, 1);
	g_assert_cmpstr(wg_target_get_sources(wg_spec_get_target(spec, 0))[0],
		==, "src/main.c");
}

/* The gobject example names a wasm sysroot. Planning it needs that tree. */
static void
test_spec_example_gobject(void)
{
	g_autoptr(WgSpec) spec = NULL;
	g_autoptr(GError) error = NULL;
	g_autofree gchar *spec_path = NULL;
	const gchar * const *packages;
	const gchar * const *sources;

	spec_path = g_build_filename(WG_SOURCE_DIR, "examples", "gobject",
		"wasm-spec.yaml", NULL);
	spec = wg_spec_load_file(spec_path, &error);
	g_assert_no_error(error);
	g_assert_cmpint(wg_spec_get_runtime(spec), ==, WG_RUNTIME_EMSCRIPTEN);
	packages = wg_spec_get_packages(spec);
	g_assert_cmpstr(packages[0], ==, "glib-2.0");
	g_assert_cmpstr(packages[1], ==, "gobject-2.0");
	g_assert_null(packages[2]);
	g_assert_cmpuint(wg_spec_get_n_targets(spec), ==, 1);
	sources = wg_target_get_sources(wg_spec_get_target(spec, 0));
	g_assert_cmpstr(sources[0], ==, "src/demo-counter.c");
	g_assert_cmpstr(sources[1], ==, "src/main.c");
	g_assert_null(sources[2]);
}

int
main(
	int   argc,
	char **argv
){
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);

	g_test_add_func("/spec/valid", test_spec_valid);
	g_test_add_func("/spec/defaults", test_spec_defaults);
	g_test_add_func("/spec/unknown-key", test_spec_unknown_key);
	g_test_add_func("/spec/sources-not-sequence", test_spec_sources_not_sequence);
	g_test_add_func("/spec/missing-name", test_spec_missing_name);
	g_test_add_func("/spec/empty-targets", test_spec_empty_targets);
	g_test_add_func("/spec/duplicate-target", test_spec_duplicate_target);
	g_test_add_func("/spec/bad-runtime", test_spec_bad_runtime);
	g_test_add_func("/spec/not-a-mapping", test_spec_not_a_mapping);
	g_test_add_func("/spec/setters", test_spec_setters);
	g_test_add_func("/spec/example-gobject", test_spec_example_gobject);

	return g_test_run();
}
