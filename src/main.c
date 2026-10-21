/* main.c
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * gwasm. The library owns the spec and the build. This file parses
 * arguments, applies the CLI overrides, and prints results.
 *
 * stdout is machine output: plan YAML, or one module path per line.
 * Diagnostics go to stderr.
 */

#include "wasm-glib.h"

#include <errno.h>
#include <glib/gstdio.h>
#include <string.h>
#include <sys/wait.h>

static gchar *opt_directory = NULL;
static gchar *opt_output = NULL;
static gchar *opt_cc = NULL;
static gchar *opt_sysroot = NULL;
static gboolean opt_container = FALSE;
static gchar *opt_container_image = NULL;
static gboolean opt_version = FALSE;
static gboolean opt_license = FALSE;

/* Tag matches config.mk. --container-image replaces the whole reference. */
#define WG_CONTAINER_IMAGE \
	"quay.io/zachpodbielniak/wasm-glib:" WG_VERSION

static const GOptionEntry entries[] = {
	{ "directory", 'C', 0, G_OPTION_ARG_FILENAME, &opt_directory,
	  "Change to DIR before doing anything", "DIR" },
	{ "output", 'o', 0, G_OPTION_ARG_FILENAME, &opt_output,
	  "Override output.directory from the spec", "DIR" },
	{ "cc", 0, 0, G_OPTION_ARG_STRING, &opt_cc,
	  "Override toolchain.cc", "COMPILER" },
	{ "sysroot", 0, 0, G_OPTION_ARG_STRING, &opt_sysroot,
	  "Override toolchain.sysroot", "DIR" },
	{ "container", 0, 0, G_OPTION_ARG_NONE, &opt_container,
	  "Run the command in the wasm-glib image via podman", NULL },
	{ "container-image", 0, 0, G_OPTION_ARG_STRING, &opt_container_image,
	  "Image used by --container", "IMAGE" },
	{ "version", 'v', 0, G_OPTION_ARG_NONE, &opt_version,
	  "Print the version and exit", NULL },
	{ "license", 0, 0, G_OPTION_ARG_NONE, &opt_license,
	  "Print the license and exit", NULL },
	{ NULL, 0, 0, 0, NULL, NULL, NULL }
};

static const gchar license_text[] =
	"gwasm " WG_VERSION "\n"
	"Copyright (C) 2026 Zach Podbielniak\n"
	"SPDX-License-Identifier: AGPL-3.0-or-later\n"
	"\n"
	"This program is free software: you can redistribute it and/or modify\n"
	"it under the terms of the GNU Affero General Public License as published\n"
	"by the Free Software Foundation, either version 3 of the License, or\n"
	"(at your option) any later version.\n"
	"\n"
	"This program is distributed in the hope that it will be useful,\n"
	"but WITHOUT ANY WARRANTY; without even the implied warranty of\n"
	"MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the\n"
	"GNU Affero General Public License for more details.\n"
	"\n"
	"You should have received a copy of the GNU Affero General Public License\n"
	"along with this program. If not, see <https://www.gnu.org/licenses/>.\n"
	"\n"
	"The full license text is in the LICENSE file distributed with the source.\n";

static const gchar spec_template[] =
	"name: hello\n"
	"version: \"0.1.0\"\n"
	"runtime: wasi\n"
	"cflags:\n"
	"  - -std=gnu89\n"
	"  - -Wall\n"
	"  - -Wextra\n"
	"output:\n"
	"  directory: build/wasm\n"
	"targets:\n"
	"  - name: hello\n"
	"    kind: executable\n"
	"    sources:\n"
	"      - src/main.c\n"
	"# Uncomment once a WASI sysroot is installed. On Fedora that is\n"
	"# wasi-libc-devel + wasi-libc-static and this path:\n"
	"# toolchain:\n"
	"#   sysroot: /usr/wasm32-wasi\n"
	"# Or export WASI_SYSROOT=/usr/wasm32-wasi instead of editing this file.\n"
	"# packages lists pkg-config names that must already be cross-built\n"
	"# for the runtime. The host glib2-devel is not one of those.\n"
	"# packages:\n"
	"#   - glib-2.0\n";

static const gchar main_template[] =
	"#include <stdio.h>\n"
	"\n"
	"int\n"
	"main(\n"
	"\tint argc,\n"
	"\tchar **argv\n"
	"){\n"
	"\t(void)argc;\n"
	"\t(void)argv;\n"
	"\n"
	"\tprintf(\"hello from wasm\\n\");\n"
	"\treturn 0;\n"
	"}\n";

static gint
fail(const GError *error)
{
	g_printerr("%s\n", error->message);

	if (error->code == WG_ERROR_TOOLCHAIN)
		return 2;
	if (error->code == WG_ERROR_COMPILE || error->code == WG_ERROR_LINK)
		return 3;
	if (error->code == WG_ERROR_IO)
		return 4;
	return 1;
}

static gboolean
blank_sysroot(WgToolchain *toolchain)
{
	const gchar *sysroot;

	sysroot = wg_toolchain_get_sysroot(toolchain);
	return sysroot == NULL || sysroot[0] == '\0';
}

static void
apply_overrides(WgSpec *spec)
{
	WgToolchain *toolchain;
	const gchar *env_sysroot;

	if (opt_output != NULL)
		wg_spec_set_output_directory(spec, opt_output);

	toolchain = wg_spec_get_toolchain(spec);

	if (opt_cc != NULL)
		wg_toolchain_set_cc(toolchain, opt_cc);

	if (opt_sysroot != NULL)
		wg_toolchain_set_sysroot(toolchain, opt_sysroot);
	else if (blank_sysroot(toolchain) &&
		wg_spec_get_runtime(spec) == WG_RUNTIME_WASI)
	{
		env_sysroot = g_getenv("WASI_SYSROOT");
		if (env_sysroot != NULL && env_sysroot[0] != '\0')
			wg_toolchain_set_sysroot(toolchain, env_sysroot);
	}
}

static WgBuilder *
open_builder(
	const gchar  *spec_path,
	GError      **error
){
	g_autofree gchar *absolute = NULL;
	g_autofree gchar *project_dir = NULL;
	g_autoptr(WgSpec) spec = NULL;

	if (!g_file_test(spec_path, G_FILE_TEST_IS_REGULAR))
	{
		g_set_error(error, WG_ERROR, WG_ERROR_IO,
			"spec '%s' does not exist", spec_path);
		return NULL;
	}

	absolute = g_canonicalize_filename(spec_path, NULL);
	project_dir = g_path_get_dirname(absolute);
	spec = wg_spec_load_file(absolute, error);
	if (spec == NULL)
		return NULL;

	apply_overrides(spec);
	return wg_builder_new(spec, project_dir);
}

static gint
cmd_plan(const gchar *spec_path)
{
	g_autoptr(WgBuilder) builder = NULL;
	g_autoptr(WgPlan) plan = NULL;
	g_autoptr(GError) error = NULL;
	g_autofree gchar *yaml = NULL;

	builder = open_builder(spec_path, &error);
	if (builder == NULL)
		return fail(error);

	plan = wg_builder_plan(builder, &error);
	if (plan == NULL)
		return fail(error);

	yaml = wg_plan_to_yaml(plan);
	g_print("%s", yaml);
	return 0;
}

static gint
cmd_validate(const gchar *spec_path)
{
	g_autoptr(WgBuilder) builder = NULL;
	g_autoptr(WgPlan) plan = NULL;
	g_autoptr(GError) error = NULL;

	builder = open_builder(spec_path, &error);
	if (builder == NULL)
		return fail(error);

	/* Planning is the validation: structure, sources, and pkg-config. */
	plan = wg_builder_plan(builder, &error);
	if (plan == NULL)
		return fail(error);

	return 0;
}

static gint
cmd_build(const gchar *spec_path)
{
	g_autoptr(WgBuilder) builder = NULL;
	g_autoptr(WgBuildResult) result = NULL;
	g_autoptr(GError) error = NULL;
	const gchar *log;
	guint i;

	builder = open_builder(spec_path, &error);
	if (builder == NULL)
		return fail(error);

	result = wg_builder_build(builder, &error);
	if (result == NULL)
		return fail(error);

	log = wg_build_result_get_log(result);
	if (log != NULL && log[0] != '\0')
		g_printerr("%s", log);

	for (i = 0; i < wg_build_result_get_n_outputs(result); i++)
		g_print("%s\n", wg_build_result_get_output(result, i));

	return 0;
}

static gint
cmd_init(const gchar *dir)
{
	g_autofree gchar *spec_path = NULL;
	g_autofree gchar *src_dir = NULL;
	g_autofree gchar *main_path = NULL;
	g_autoptr(GError) error = NULL;

	if (dir == NULL || dir[0] == '\0')
		dir = ".";

	spec_path = g_build_filename(dir, "wasm-spec.yaml", NULL);
	src_dir = g_build_filename(dir, "src", NULL);
	main_path = g_build_filename(src_dir, "main.c", NULL);

	if (g_file_test(spec_path, G_FILE_TEST_EXISTS))
	{
		g_printerr("%s already exists\n", spec_path);
		return 1;
	}
	if (g_file_test(main_path, G_FILE_TEST_EXISTS))
	{
		g_printerr("%s already exists\n", main_path);
		return 1;
	}
	if (g_mkdir_with_parents(src_dir, 0755) != 0)
	{
		g_printerr("cannot create '%s': %s\n", src_dir, g_strerror(errno));
		return 4;
	}
	if (!g_file_set_contents(spec_path, spec_template, -1, &error))
		return fail(error);
	if (!g_file_set_contents(main_path, main_template, -1, &error))
		return fail(error);

	g_print("%s\n%s\n", spec_path, main_path);
	return 0;
}

static gboolean
known_command(const gchar *command)
{
	return g_strcmp0(command, "build") == 0 ||
		g_strcmp0(command, "plan") == 0 ||
		g_strcmp0(command, "validate") == 0 ||
		g_strcmp0(command, "init") == 0;
}

/*
 * Pulls COMMAND and the optional path out of argv after GOption has
 * removed flags. Rejects usage errors here so --container does not
 * start podman for a typo.
 */
static gboolean
take_command(
	gint           argc,
	gchar        **argv,
	const gchar  **command,
	const gchar  **argument,
	gint          *exit_code
){
	if (argc < 2)
	{
		g_printerr("a command is required: build, plan, validate, init\n");
		*exit_code = 1;
		return FALSE;
	}

	*command = argv[1];
	*argument = argc >= 3 ? argv[2] : NULL;

	if (argc > 3)
	{
		g_printerr("unexpected argument '%s'\n", argv[3]);
		*exit_code = 1;
		return FALSE;
	}

	if (!known_command(*command))
	{
		g_printerr("unknown command '%s'\n", *command);
		g_printerr("commands: build, plan, validate, init\n");
		*exit_code = 1;
		return FALSE;
	}

	if (g_strcmp0(*command, "init") == 0 &&
		(opt_output != NULL || opt_cc != NULL || opt_sysroot != NULL))
	{
		g_printerr("init does not take --output, --cc, or --sysroot\n");
		*exit_code = 1;
		return FALSE;
	}

	if (g_strcmp0(*command, "init") != 0 && *argument == NULL)
		*argument = "wasm-spec.yaml";

	return TRUE;
}

static gboolean
path_is_inside(
	const gchar *parent,
	const gchar *child
){
	gsize length;

	if (parent == NULL || child == NULL)
		return FALSE;
	if (g_strcmp0(parent, child) == 0)
		return TRUE;

	length = strlen(parent);
	if (length == 0 || !g_str_has_prefix(child, parent))
		return FALSE;
	if (parent[length - 1] == '/')
		return TRUE;
	return child[length] == '/';
}

/* Paths under /usr belong to the image (clang, the WASI sysroot). */
static gboolean
path_is_image(const gchar *path)
{
	return path_is_inside("/usr", path);
}

typedef struct {
	gchar    *path;
	gboolean  readonly;
} ContainerMount;

static void
container_mount_free(gpointer data)
{
	ContainerMount *mount;

	mount = (ContainerMount *)data;
	g_free(mount->path);
	g_free(mount);
}

static gboolean
mounts_cover(
	GPtrArray   *mounts,
	const gchar *path
){
	guint i;

	for (i = 0; i < mounts->len; i++)
	{
		ContainerMount *mount;

		mount = (ContainerMount *)g_ptr_array_index(mounts, i);
		if (path_is_inside(mount->path, path))
			return TRUE;
	}
	return FALSE;
}

static void
mount_add(
	GPtrArray   *mounts,
	const gchar *path,
	gboolean     readonly
){
	ContainerMount *mount;

	if (path == NULL || path[0] == '\0')
		return;
	if (path_is_image(path) || mounts_cover(mounts, path))
		return;

	mount = g_new0(ContainerMount, 1);
	mount->path = g_strdup(path);
	mount->readonly = readonly;
	g_ptr_array_add(mounts, mount);
}

static gboolean
ensure_dir(
	const gchar  *path,
	GError      **error
){
	if (g_file_test(path, G_FILE_TEST_IS_DIR))
		return TRUE;
	if (g_mkdir_with_parents(path, 0755) == 0)
		return TRUE;

	g_set_error(error, WG_ERROR, WG_ERROR_IO,
		"cannot create '%s': %s", path, g_strerror(errno));
	return FALSE;
}

/*
 * Same-path mounts: the container sees the host path, so `gwasm build`
 * prints paths the host can open. A directory already covered by a
 * parent mount is skipped. /usr is never mounted over the image.
 */
static gboolean
collect_mounts(
	const gchar  *command,
	const gchar  *argument,
	const gchar  *cwd,
	GPtrArray    *mounts,
	GError      **error
){
	g_autofree gchar *project = NULL;

	mount_add(mounts, cwd, FALSE);

	if (argument != NULL && argument[0] != '\0')
	{
		g_autofree gchar *absolute = NULL;

		absolute = g_canonicalize_filename(argument, cwd);
		if (g_strcmp0(command, "init") == 0)
			project = g_strdup(absolute);
		else
			project = g_path_get_dirname(absolute);
	}
	else
		project = g_strdup(cwd);

	if (g_strcmp0(command, "init") == 0 &&
		!path_is_inside(cwd, project))
	{
		if (!ensure_dir(project, error))
			return FALSE;
	}

	if (g_file_test(project, G_FILE_TEST_IS_DIR))
		mount_add(mounts, project, FALSE);

	if (opt_output != NULL)
	{
		g_autofree gchar *output = NULL;

		output = g_canonicalize_filename(opt_output, project);
		if (!mounts_cover(mounts, output) && !path_is_image(output))
		{
			if (!ensure_dir(output, error))
				return FALSE;
			mount_add(mounts, output, FALSE);
		}
	}

	if (opt_sysroot != NULL && g_path_is_absolute(opt_sysroot))
	{
		g_autofree gchar *sysroot = NULL;

		sysroot = g_canonicalize_filename(opt_sysroot, cwd);
		if (g_file_test(sysroot, G_FILE_TEST_IS_DIR))
			mount_add(mounts, sysroot, TRUE);
	}

	return TRUE;
}

/*
 * Re-exec this command inside the image. The inner gwasm does not see
 * --container, so this cannot recurse. Host WASI_SYSROOT is not passed
 * in; the image sets that variable to /usr/wasm32-wasi.
 */
static gint
run_in_container(
	gint    argc,
	gchar **argv
){
	const gchar *command;
	const gchar *argument;
	const gchar *image;
	g_autofree gchar *cwd = NULL;
	g_autoptr(GPtrArray) mounts = NULL;
	g_autoptr(GPtrArray) podman_argv = NULL;
	g_auto(GStrv) stolen = NULL;
	g_autoptr(GError) error = NULL;
	gint status;
	gint exit_code;
	guint i;

	exit_code = 1;
	if (!take_command(argc, argv, &command, &argument, &exit_code))
		return exit_code;

	cwd = g_get_current_dir();
	mounts = g_ptr_array_new_with_free_func(container_mount_free);
	if (!collect_mounts(command, argument, cwd, mounts, &error))
		return fail(error);

	if (opt_container_image != NULL && opt_container_image[0] != '\0')
		image = opt_container_image;
	else
		image = WG_CONTAINER_IMAGE;

	podman_argv = g_ptr_array_new_with_free_func(g_free);
	g_ptr_array_add(podman_argv, g_strdup("podman"));
	g_ptr_array_add(podman_argv, g_strdup("run"));
	g_ptr_array_add(podman_argv, g_strdup("--rm"));

	for (i = 0; i < mounts->len; i++)
	{
		ContainerMount *mount;
		gchar *spec;

		mount = (ContainerMount *)g_ptr_array_index(mounts, i);
		spec = g_strdup_printf("%s:%s:%s",
			mount->path, mount->path,
			mount->readonly ? "ro,Z" : "Z");
		g_ptr_array_add(podman_argv, g_strdup("-v"));
		g_ptr_array_add(podman_argv, spec);
	}

	g_ptr_array_add(podman_argv, g_strdup("-w"));
	g_ptr_array_add(podman_argv, g_strdup(cwd));
	g_ptr_array_add(podman_argv, g_strdup(image));
	g_ptr_array_add(podman_argv, g_strdup(command));
	if (argument != NULL)
		g_ptr_array_add(podman_argv, g_strdup(argument));
	if (opt_output != NULL)
	{
		g_ptr_array_add(podman_argv, g_strdup("-o"));
		g_ptr_array_add(podman_argv, g_strdup(opt_output));
	}
	if (opt_cc != NULL)
	{
		g_ptr_array_add(podman_argv, g_strdup("--cc"));
		g_ptr_array_add(podman_argv, g_strdup(opt_cc));
	}
	if (opt_sysroot != NULL)
	{
		g_ptr_array_add(podman_argv, g_strdup("--sysroot"));
		g_ptr_array_add(podman_argv, g_strdup(opt_sysroot));
	}
	g_ptr_array_add(podman_argv, NULL);

	stolen = (gchar **)g_ptr_array_free(
		(GPtrArray *)g_steal_pointer(&podman_argv), FALSE);

	status = 0;
	if (!g_spawn_sync(NULL, stolen, NULL, G_SPAWN_SEARCH_PATH,
		NULL, NULL, NULL, NULL, &status, &error))
	{
		g_printerr("cannot run podman: %s\n", error->message);
		return 2;
	}

	if (WIFEXITED(status))
		return WEXITSTATUS(status);

	g_printerr("podman did not exit\n");
	return 2;
}

static gint
run_command(
	gint    argc,
	gchar **argv
){
	const gchar *command;
	const gchar *argument;
	gint exit_code;

	exit_code = 1;
	if (!take_command(argc, argv, &command, &argument, &exit_code))
		return exit_code;

	if (g_strcmp0(command, "init") == 0)
		return cmd_init(argument);
	if (g_strcmp0(command, "build") == 0)
		return cmd_build(argument);
	if (g_strcmp0(command, "plan") == 0)
		return cmd_plan(argument);
	if (g_strcmp0(command, "validate") == 0)
		return cmd_validate(argument);

	g_printerr("unknown command '%s'\n", command);
	return 1;
}

int
main(
	int   argc,
	char **argv
){
	g_autoptr(GOptionContext) context = NULL;
	g_autoptr(GError) error = NULL;

	context = g_option_context_new("COMMAND [SPEC]");
	g_option_context_set_summary(context,
		"Build C projects into WebAssembly from a wasm-spec.yaml.");
	g_option_context_set_description(context,
		"Commands:\n"
		"  build [SPEC]      Compile and link (default SPEC: wasm-spec.yaml)\n"
		"  plan [SPEC]       Print the compiler commands and do not run them\n"
		"  validate [SPEC]   Load the spec, check sources, and resolve packages\n"
		"  init [DIR]        Write a starter wasm-spec.yaml and src/main.c\n"
		"\n"
		"Examples:\n"
		"  gwasm init .\n"
		"  gwasm validate wasm-spec.yaml\n"
		"  gwasm plan\n"
		"  gwasm build -C projects/hello\n"
		"  gwasm --container build\n"
		"  gwasm --container build -C projects/hello\n"
		"  WASI_SYSROOT=/usr/wasm32-wasi gwasm build\n"
		"  gwasm build --cc clang --sysroot /usr/wasm32-wasi\n"
		"\n"
		"gwasm runs on the host. It does not ship a WASI build of GLib.\n"
		"packages in the spec are looked up with the target's pkg-config.\n"
		"--container runs the same command inside\n"
		"quay.io/zachpodbielniak/wasm-glib:" WG_VERSION ".\n"
		"The project is mounted at the same path, so output paths stay valid\n"
		"on the host. The image supplies clang, the WASI sysroot, and emcc.\n"
		"emcc comes from emsdk. Fedora has no emscripten package.\n");
	g_option_context_add_main_entries(context, entries, NULL);

	if (!g_option_context_parse(context, &argc, &argv, &error))
	{
		g_printerr("%s\n", error->message);
		return 1;
	}

	if (opt_version)
	{
		g_print("gwasm %s\n", wg_get_version());
		return 0;
	}

	if (opt_license)
	{
		g_print("%s", license_text);
		return 0;
	}

	if (opt_directory != NULL && g_chdir(opt_directory) != 0)
	{
		g_printerr("cannot change to '%s': %s\n",
			opt_directory, g_strerror(errno));
		return 4;
	}

	if (opt_container)
		return run_in_container(argc, argv);

	return run_command(argc, argv);
}
