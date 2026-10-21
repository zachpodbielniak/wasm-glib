/* wg-builder.c
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Builds the argv a WASI or Emscripten compile would use, then runs it.
 *
 * WASI executable:  clang --target=wasm32-wasi --sysroot=... -c/-o
 * WASI link:        -nodefaultlibs, and -lc last. Fedora has no wasm
 *                   compiler-rt, so the default link looks for a
 *                   libclang_rt.builtins.a that is not installed.
 * WASI library:     the same, plus -mexec-model=reactor and --export
 * Emscripten:       emcc, no --target. Exports become
 *                   -sEXPORTED_FUNCTIONS=[_sym]. A library is a SIDE_MODULE.
 *
 * The host GLib is never passed to the cross compiler. packages are
 * resolved with the spec's pkg-config, which must be pointed at a
 * sysroot where those libraries were actually built for the runtime.
 */

#include "wasm-glib.h"
#include "wg-internal.h"

#include <errno.h>
#include <string.h>
#include <sys/wait.h>

struct _WgBuilder {
	GObject parent_instance;
};

typedef struct {
	WgSpec *spec;
	gchar  *project_dir;
} WgBuilderPrivate;

G_DEFINE_TYPE_WITH_PRIVATE(WgBuilder, wg_builder, G_TYPE_OBJECT)

struct _WgBuildResult {
	GObject parent_instance;
};

typedef struct {
	GPtrArray *outputs;
	gchar     *log;
} WgBuildResultPrivate;

G_DEFINE_TYPE_WITH_PRIVATE(WgBuildResult, wg_build_result, G_TYPE_OBJECT)

typedef struct {
	gchar     *cc;
	gchar     *triple;
	gchar     *sysroot;
	WgRuntime  runtime;
} ResolvedTool;

static gboolean
blank(const gchar *text)
{
	return text == NULL || text[0] == '\0';
}

static gchar *
resolve_path(
	const gchar *project_dir,
	const gchar *path
){
	if (g_path_is_absolute(path))
		return g_strdup(path);
	return g_build_filename(project_dir, path, NULL);
}

/*
 * PKG_CONFIG_PATH is a colon-separated list. Each relative entry is
 * from the spec directory, so a spec can name sysroot/lib/pkgconfig
 * and still work when gwasm is started from another directory.
 * Absolute entries are copied. Empty entries are dropped.
 */
static gchar *
resolve_pkg_config_path(
	const gchar *project_dir,
	const gchar *path
){
	gchar **parts;
	GString *joined;
	guint i;

	parts = g_strsplit(path, ":", -1);
	joined = g_string_new(NULL);

	for (i = 0; parts[i] != NULL; i++)
	{
		gchar *resolved;

		if (parts[i][0] == '\0')
			continue;
		resolved = resolve_path(project_dir, parts[i]);
		if (joined->len > 0)
			g_string_append_c(joined, ':');
		g_string_append(joined, resolved);
		g_free(resolved);
	}

	g_strfreev(parts);
	return g_string_free(joined, FALSE);
}

/* A bare name is looked up on PATH. A relative path is from the spec. */
static gchar *
resolve_tool(
	const gchar *project_dir,
	const gchar *tool
){
	if (blank(tool))
		return NULL;
	if (g_path_is_absolute(tool) || strchr(tool, '/') != NULL)
		return resolve_path(project_dir, tool);
	return g_strdup(tool);
}

static GPtrArray *
argv_new(void)
{
	return g_ptr_array_new_with_free_func(g_free);
}

static void
argv_add(
	GPtrArray   *argv,
	const gchar *arg
){
	g_ptr_array_add(argv, g_strdup(arg != NULL ? arg : ""));
}

static void
argv_add_owned(
	GPtrArray *argv,
	gchar     *arg
){
	g_ptr_array_add(argv, arg);
}

static void
argv_add_strv(
	GPtrArray            *argv,
	const gchar * const  *args
){
	guint i;

	if (args == NULL)
		return;

	for (i = 0; args[i] != NULL; i++)
		argv_add(argv, args[i]);
}

static void
argv_add_parsed(
	GPtrArray            *argv,
	const gchar * const  *args
){
	argv_add_strv(argv, args);
}

static gchar **
argv_steal(GPtrArray *argv)
{
	g_ptr_array_set_free_func(argv, NULL);
	g_ptr_array_add(argv, NULL);
	return (gchar **)g_ptr_array_free(argv, FALSE);
}

static void
argv_add_includes(
	GPtrArray            *argv,
	const gchar          *project_dir,
	const gchar * const  *includes
){
	guint i;

	if (includes == NULL)
		return;

	for (i = 0; includes[i] != NULL; i++)
	{
		gchar *path;

		path = resolve_path(project_dir, includes[i]);
		argv_add(argv, "-I");
		argv_add(argv, path);
		g_free(path);
	}
}

static void
argv_add_libs(
	GPtrArray            *argv,
	const gchar * const  *libs
){
	guint i;

	if (libs == NULL)
		return;

	for (i = 0; libs[i] != NULL; i++)
	{
		if (libs[i][0] == '-')
			argv_add(argv, libs[i]);
		else
			argv_add_owned(argv, g_strdup_printf("-l%s", libs[i]));
	}
}

static void
argv_add_frontend(
	GPtrArray          *argv,
	const ResolvedTool *tool
){
	argv_add(argv, tool->cc);

	/*
	 * emcc is its own driver and rejects a foreign --target. The
	 * WASI triple is passed only to clang.
	 */
	if (tool->runtime == WG_RUNTIME_WASI && !blank(tool->triple))
		argv_add_owned(argv, g_strdup_printf("--target=%s", tool->triple));

	if (!blank(tool->sysroot))
		argv_add_owned(argv, g_strdup_printf("--sysroot=%s", tool->sysroot));
}

static gchar *
object_leaf(const gchar *source)
{
	gchar *copy;
	gsize length;

	copy = g_strdup(source);

	{
		gchar *cursor;

		for (cursor = copy; *cursor != '\0'; cursor++)
		{
			if (*cursor == '/' || *cursor == '\\')
				*cursor = '_';
		}
	}

	length = strlen(copy);
	if (length > 2 && g_str_has_suffix(copy, ".c"))
		copy[length - 1] = 'o';
	else
	{
		gchar *with_suffix;

		with_suffix = g_strdup_printf("%s.o", copy);
		g_free(copy);
		copy = with_suffix;
	}

	return copy;
}

static gchar *
module_path(
	WgSpec      *spec,
	WgTarget    *target,
	const gchar *project_dir,
	const gchar *output_dir,
	guint        n_targets
){
	const gchar *module;
	const gchar *stem;
	gchar *filename;
	gchar *path;

	module = wg_spec_get_module(spec);

	if (n_targets == 1 && !blank(module))
	{
		if (g_path_is_absolute(module) || strchr(module, '/') != NULL)
			return resolve_path(project_dir, module);
		return g_build_filename(output_dir, module, NULL);
	}

	if (n_targets == 1)
		stem = wg_spec_get_name(spec);
	else
		stem = wg_target_get_name(target);

	if (wg_spec_get_runtime(spec) == WG_RUNTIME_EMSCRIPTEN)
		filename = g_strdup_printf("%s.js", stem);
	else
		filename = g_strdup_printf("%s.wasm", stem);

	path = g_build_filename(output_dir, filename, NULL);
	g_free(filename);
	return path;
}

static gchar *
emscripten_exports(const gchar * const *exports)
{
	GString *text;
	guint i;
	gboolean any;

	if (exports == NULL || exports[0] == NULL)
		return NULL;

	text = g_string_new("-sEXPORTED_FUNCTIONS=[");
	any = FALSE;

	for (i = 0; exports[i] != NULL; i++)
	{
		if (exports[i][0] == '\0')
			continue;
		if (any)
			g_string_append_c(text, ',');
		any = TRUE;
		if (exports[i][0] != '_')
			g_string_append_c(text, '_');
		g_string_append(text, exports[i]);
	}

	g_string_append_c(text, ']');

	if (!any)
	{
		g_string_free(text, TRUE);
		return NULL;
	}

	return g_string_free(text, FALSE);
}

static gboolean
query_packages(
	WgBuilder             *self,
	const gchar           *pkg_config,
	const gchar * const   *packages,
	gchar               ***cflags_out,
	gchar               ***libs_out,
	GError               **error
){
	WgBuilderPrivate *priv;
	WgToolchain *toolchain;
	gchar **env;
	GPtrArray *argv;
	gchar **stolen;
	gchar *stdout_text;
	gchar *stderr_text;
	gchar *which[2];
	gint status;
	guint pass;

	*cflags_out = NULL;
	*libs_out = NULL;

	if (packages == NULL || packages[0] == NULL)
		return TRUE;

	priv = wg_builder_get_instance_private(self);
	toolchain = wg_spec_get_toolchain(priv->spec);

	env = g_get_environ();
	env = g_environ_setenv(env, "PKG_CONFIG_ALLOW_CROSS", "1", TRUE);

	if (!blank(wg_toolchain_get_pkg_config_path(toolchain)))
	{
		gchar *pkg_config_path;

		pkg_config_path = resolve_pkg_config_path(priv->project_dir,
			wg_toolchain_get_pkg_config_path(toolchain));
		if (!blank(pkg_config_path))
		{
			env = g_environ_setenv(env, "PKG_CONFIG_PATH",
				pkg_config_path, TRUE);
		}
		g_free(pkg_config_path);
	}

	if (!blank(wg_toolchain_get_pkg_config_sysroot(toolchain)))
	{
		gchar *sysroot;

		sysroot = resolve_path(priv->project_dir,
			wg_toolchain_get_pkg_config_sysroot(toolchain));
		env = g_environ_setenv(env, "PKG_CONFIG_SYSROOT_DIR", sysroot, TRUE);
		g_free(sysroot);
	}

	which[0] = "--cflags";
	which[1] = "--libs";

	for (pass = 0; pass < 2; pass++)
	{
		GError *spawn_error;
		gchar **parsed;

		argv = argv_new();
		argv_add(argv, pkg_config);
		argv_add(argv, which[pass]);
		argv_add_strv(argv, packages);
		stolen = argv_steal(argv);

		stdout_text = NULL;
		stderr_text = NULL;
		spawn_error = NULL;
		status = 0;

		if (!g_spawn_sync(NULL, stolen, env, G_SPAWN_SEARCH_PATH,
			NULL, NULL, &stdout_text, &stderr_text, &status, &spawn_error))
		{
			g_set_error(error, WG_ERROR, WG_ERROR_TOOLCHAIN,
				"cannot run %s: %s",
				pkg_config,
				spawn_error != NULL ? spawn_error->message : "unknown error");
			g_clear_error(&spawn_error);
			g_strfreev(stolen);
			g_strfreev(env);
			g_free(stdout_text);
			g_free(stderr_text);
			return FALSE;
		}

		g_strfreev(stolen);

		if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
		{
			g_set_error(error, WG_ERROR, WG_ERROR_TOOLCHAIN,
				"%s %s failed: %s",
				pkg_config,
				which[pass],
				stderr_text != NULL && stderr_text[0] != '\0'
					? stderr_text
					: "non-zero exit");
			g_strfreev(env);
			g_free(stdout_text);
			g_free(stderr_text);
			return FALSE;
		}

		g_free(stderr_text);

		if (stdout_text == NULL)
			stdout_text = g_strdup("");

		g_strdelimit(stdout_text, "\n\r", ' ');
		g_strstrip(stdout_text);

		parsed = NULL;
		if (stdout_text[0] != '\0')
		{
			GError *parse_error;

			parse_error = NULL;
			if (!g_shell_parse_argv(stdout_text, NULL, &parsed, &parse_error))
			{
				g_set_error(error, WG_ERROR, WG_ERROR_TOOLCHAIN,
					"cannot parse %s %s output: %s",
					pkg_config,
					which[pass],
					parse_error != NULL ? parse_error->message : stdout_text);
				g_clear_error(&parse_error);
				g_free(stdout_text);
				g_strfreev(env);
				return FALSE;
			}
		}

		g_free(stdout_text);

		if (pass == 0)
			*cflags_out = parsed;
		else
			*libs_out = parsed;
	}

	g_strfreev(env);
	return TRUE;
}

static gboolean
fill_tool(
	WgBuilder    *self,
	ResolvedTool *tool,
	GError      **error
){
	WgBuilderPrivate *priv;
	WgToolchain *toolchain;
	const gchar *cc;
	const gchar *triple;
	const gchar *sysroot;

	priv = wg_builder_get_instance_private(self);
	toolchain = wg_spec_get_toolchain(priv->spec);
	tool->runtime = wg_spec_get_runtime(priv->spec);

	cc = wg_toolchain_get_cc(toolchain);
	if (blank(cc))
		cc = tool->runtime == WG_RUNTIME_EMSCRIPTEN ? "emcc" : "clang";
	tool->cc = resolve_tool(priv->project_dir, cc);

	triple = wg_toolchain_get_target(toolchain);
	if (blank(triple) && tool->runtime == WG_RUNTIME_WASI)
		triple = "wasm32-wasi";
	if (tool->runtime == WG_RUNTIME_EMSCRIPTEN)
		tool->triple = NULL;
	else
		tool->triple = g_strdup(triple);

	sysroot = wg_toolchain_get_sysroot(toolchain);
	if (blank(sysroot))
		tool->sysroot = NULL;
	else
		tool->sysroot = resolve_path(priv->project_dir, sysroot);

	if (blank(tool->cc))
	{
		g_set_error(error, WG_ERROR, WG_ERROR_TOOLCHAIN,
			"compiler is not set");
		return FALSE;
	}

	return TRUE;
}

static void
clear_tool(ResolvedTool *tool)
{
	g_free(tool->cc);
	g_free(tool->triple);
	g_free(tool->sysroot);
	tool->cc = NULL;
	tool->triple = NULL;
	tool->sysroot = NULL;
}

static gboolean
source_exists(
	const gchar *path,
	GError     **error
){
	if (!g_file_test(path, G_FILE_TEST_IS_REGULAR))
	{
		g_set_error(error, WG_ERROR, WG_ERROR_IO,
			"source '%s' does not exist", path);
		return FALSE;
	}
	return TRUE;
}

static void
wg_builder_dispose(GObject *object)
{
	WgBuilder *self;
	WgBuilderPrivate *priv;

	self = WG_BUILDER(object);
	priv = wg_builder_get_instance_private(self);
	g_clear_object(&priv->spec);

	G_OBJECT_CLASS(wg_builder_parent_class)->dispose(object);
}

static void
wg_builder_finalize(GObject *object)
{
	WgBuilder *self;
	WgBuilderPrivate *priv;

	self = WG_BUILDER(object);
	priv = wg_builder_get_instance_private(self);
	g_free(priv->project_dir);

	G_OBJECT_CLASS(wg_builder_parent_class)->finalize(object);
}

static void
wg_builder_class_init(WgBuilderClass *klass)
{
	GObjectClass *object_class;

	object_class = G_OBJECT_CLASS(klass);
	object_class->dispose = wg_builder_dispose;
	object_class->finalize = wg_builder_finalize;
}

static void
wg_builder_init(WgBuilder *self)
{
	(void)self;
}

WgBuilder *
wg_builder_new(
	WgSpec      *spec,
	const gchar *project_dir
){
	WgBuilder *self;
	WgBuilderPrivate *priv;

	g_return_val_if_fail(WG_IS_SPEC(spec), NULL);
	g_return_val_if_fail(project_dir != NULL, NULL);

	self = g_object_new(WG_TYPE_BUILDER, NULL);
	priv = wg_builder_get_instance_private(self);
	priv->spec = g_object_ref(spec);
	priv->project_dir = g_strdup(project_dir);
	return self;
}

WgPlan *
wg_builder_plan(
	WgBuilder  *self,
	GError    **error
){
	WgBuilderPrivate *priv;
	g_autoptr(WgPlan) plan = NULL;
	ResolvedTool tool;
	g_autofree gchar *output_dir = NULL;
	g_autofree gchar *pkg_config = NULL;
	g_auto(GStrv) global_cflags = NULL;
	g_auto(GStrv) global_libs = NULL;
	const gchar *pkg_config_name;
	guint n_targets;
	guint t;

	g_return_val_if_fail(WG_IS_BUILDER(self), NULL);

	priv = wg_builder_get_instance_private(self);
	memset(&tool, 0, sizeof(tool));

	if (!wg_spec_validate(priv->spec, error))
		return NULL;
	if (!fill_tool(self, &tool, error))
	{
		clear_tool(&tool);
		return NULL;
	}

	output_dir = resolve_path(priv->project_dir,
		wg_spec_get_output_directory(priv->spec));

	pkg_config_name = wg_toolchain_get_pkg_config(
		wg_spec_get_toolchain(priv->spec));
	if (blank(pkg_config_name))
		pkg_config_name = "pkg-config";
	pkg_config = resolve_tool(priv->project_dir, pkg_config_name);

	if (!query_packages(self, pkg_config, wg_spec_get_packages(priv->spec),
		&global_cflags, &global_libs, error))
	{
		clear_tool(&tool);
		return NULL;
	}

	plan = wg_plan_new();
	n_targets = wg_spec_get_n_targets(priv->spec);

	for (t = 0; t < n_targets; t++)
	{
		WgTarget *target;
		g_auto(GStrv) target_cflags = NULL;
		g_auto(GStrv) target_libs = NULL;
		g_autofree gchar *linked = NULL;
		GPtrArray *objects;
		const gchar * const *sources;
		guint s;

		target = wg_spec_get_target(priv->spec, t);
		sources = wg_target_get_sources(target);
		objects = g_ptr_array_new_with_free_func(g_free);

		if (!query_packages(self, pkg_config, wg_target_get_packages(target),
			&target_cflags, &target_libs, error))
		{
			g_ptr_array_unref(objects);
			clear_tool(&tool);
			return NULL;
		}

		for (s = 0; sources[s] != NULL; s++)
		{
			GPtrArray *argv;
			gchar *source_path;
			gchar *leaf;
			gchar *object_path;
			gchar *description;

			source_path = resolve_path(priv->project_dir, sources[s]);
			if (!source_exists(source_path, error))
			{
				g_free(source_path);
				g_ptr_array_unref(objects);
				clear_tool(&tool);
				return NULL;
			}

			leaf = object_leaf(sources[s]);
			object_path = g_build_filename(output_dir, "obj",
				wg_target_get_name(target), leaf, NULL);
			g_free(leaf);

			argv = argv_new();
			argv_add_frontend(argv, &tool);
			argv_add_strv(argv, wg_spec_get_cflags(priv->spec));
			argv_add_strv(argv, wg_target_get_cflags(target));
			argv_add_includes(argv, priv->project_dir,
				wg_spec_get_includes(priv->spec));
			argv_add_includes(argv, priv->project_dir,
				wg_target_get_includes(target));
			argv_add_parsed(argv, (const gchar * const *)global_cflags);
			argv_add_parsed(argv, (const gchar * const *)target_cflags);
			argv_add(argv, "-c");
			argv_add(argv, "-o");
			argv_add(argv, object_path);
			argv_add(argv, source_path);

			description = g_strdup_printf("compile %s", sources[s]);
			wg_plan_add_command(plan, description, argv_steal(argv));
			g_free(description);

			g_ptr_array_add(objects, object_path);
			g_free(source_path);
		}

		linked = module_path(priv->spec, target, priv->project_dir,
			output_dir, n_targets);

		{
			GPtrArray *argv;
			gchar *description;
			gchar *exported;
			guint o;

			argv = argv_new();
			argv_add_frontend(argv, &tool);

			/*
			 * Fedora's wasi-libc is at lib/wasm32-wasi. clang 22 warns
			 * that wasm32-wasi is deprecated, but wasm32-wasip1 does
			 * not search that directory, so the triple stays. The same
			 * clang looks for libclang_rt.builtins.a, which Fedora does
			 * not package for wasm. -nodefaultlibs skips that archive.
			 * -lc is appended after the user's libs so they still resolve.
			 */
			if (tool.runtime == WG_RUNTIME_WASI)
				argv_add(argv, "-nodefaultlibs");

			if (tool.runtime == WG_RUNTIME_WASI &&
				wg_target_get_kind(target) == WG_TARGET_KIND_LIBRARY)
				argv_add(argv, "-mexec-model=reactor");

			if (tool.runtime == WG_RUNTIME_EMSCRIPTEN &&
				wg_target_get_kind(target) == WG_TARGET_KIND_LIBRARY)
				argv_add(argv, "-sSIDE_MODULE=1");

			exported = emscripten_exports(wg_target_get_exports(target));
			if (tool.runtime == WG_RUNTIME_EMSCRIPTEN && exported != NULL)
				argv_add_owned(argv, exported);
			else
				g_free(exported);

			if (tool.runtime == WG_RUNTIME_WASI)
			{
				const gchar * const *exports;
				guint e;

				exports = wg_target_get_exports(target);
				for (e = 0; exports[e] != NULL; e++)
				{
					argv_add_owned(argv,
						g_strdup_printf("-Wl,--export=%s", exports[e]));
				}
			}

			argv_add(argv, "-o");
			argv_add(argv, linked);

			for (o = 0; o < objects->len; o++)
				argv_add(argv, (const gchar *)g_ptr_array_index(objects, o));

			argv_add_strv(argv, wg_spec_get_ldflags(priv->spec));
			argv_add_strv(argv, wg_target_get_ldflags(target));
			argv_add_parsed(argv, (const gchar * const *)global_libs);
			argv_add_parsed(argv, (const gchar * const *)target_libs);
			argv_add_libs(argv, wg_target_get_libs(target));
			if (tool.runtime == WG_RUNTIME_WASI)
				argv_add(argv, "-lc");

			description = g_strdup_printf("link %s", linked);
			wg_plan_add_command(plan, description, argv_steal(argv));
			g_free(description);
			wg_plan_add_output(plan, linked);
		}

		g_ptr_array_unref(objects);
	}

	clear_tool(&tool);
	return g_steal_pointer(&plan);
}

static gboolean
compiler_ready(
	const gchar  *cc,
	GError      **error
){
	gchar *found;

	if (g_path_is_absolute(cc) || strchr(cc, '/') != NULL)
	{
		if (!g_file_test(cc, G_FILE_TEST_IS_EXECUTABLE))
		{
			g_set_error(error, WG_ERROR, WG_ERROR_TOOLCHAIN,
				"compiler '%s' is not executable", cc);
			return FALSE;
		}
		return TRUE;
	}

	found = g_find_program_in_path(cc);
	if (found == NULL)
	{
		g_set_error(error, WG_ERROR, WG_ERROR_TOOLCHAIN,
			"compiler '%s' was not found in PATH", cc);
		return FALSE;
	}

	g_free(found);
	return TRUE;
}

static const gchar *
argv_option(
	const gchar * const *argv,
	const gchar         *flag
){
	guint i;

	for (i = 0; argv[i] != NULL; i++)
	{
		if (g_strcmp0(argv[i], flag) == 0 && argv[i + 1] != NULL)
			return argv[i + 1];
	}

	return NULL;
}

static gboolean
mkdir_parent(
	const gchar  *path,
	GError      **error
){
	gchar *dir;
	gint rc;

	dir = g_path_get_dirname(path);
	errno = 0;
	rc = g_mkdir_with_parents(dir, 0755);
	if (rc != 0)
	{
		g_set_error(error, WG_ERROR, WG_ERROR_IO,
			"cannot create '%s': %s",
			dir,
			g_strerror(errno));
		g_free(dir);
		return FALSE;
	}

	g_free(dir);
	return TRUE;
}

static gchar *
output_tail(const gchar *text)
{
	gsize length;
	const gsize limit = 4000;

	if (text == NULL)
		return g_strdup("");

	length = strlen(text);
	if (length <= limit)
		return g_strdup(text);

	return g_strdup(text + (length - limit));
}

WgBuildResult *
wg_builder_build(
	WgBuilder  *self,
	GError    **error
){
	WgBuilderPrivate *priv;
	g_autoptr(WgPlan) plan = NULL;
	g_autoptr(WgBuildResult) result = NULL;
	GString *log;
	guint i;

	g_return_val_if_fail(WG_IS_BUILDER(self), NULL);

	priv = wg_builder_get_instance_private(self);
	plan = wg_builder_plan(self, error);
	if (plan == NULL)
		return NULL;

	if (wg_plan_get_n_commands(plan) == 0)
	{
		g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
			"plan produced no commands");
		return NULL;
	}

	{
		WgCommand *first;
		const gchar * const *argv;

		first = wg_plan_get_command(plan, 0);
		argv = wg_command_get_argv(first);
		if (!compiler_ready(argv[0], error))
			return NULL;
	}

	log = g_string_new("");

	for (i = 0; i < wg_plan_get_n_commands(plan); i++)
	{
		WgCommand *command;
		const gchar * const *argv;
		const gchar *description;
		const gchar *output;
		gchar *stdout_text;
		gchar *stderr_text;
		GError *spawn_error;
		gint status;
		guint arg;

		command = wg_plan_get_command(plan, i);
		argv = wg_command_get_argv(command);
		description = wg_command_get_description(command);
		output = argv_option(argv, "-o");

		if (output != NULL && !mkdir_parent(output, error))
		{
			g_string_free(log, TRUE);
			return NULL;
		}

		g_string_append(log, "+");
		for (arg = 0; argv[arg] != NULL; arg++)
		{
			g_string_append_c(log, ' ');
			g_string_append(log, argv[arg]);
		}
		g_string_append_c(log, '\n');

		stdout_text = NULL;
		stderr_text = NULL;
		spawn_error = NULL;
		status = 0;

		if (!g_spawn_sync(priv->project_dir, (gchar **)argv, NULL,
			G_SPAWN_SEARCH_PATH, NULL, NULL,
			&stdout_text, &stderr_text, &status, &spawn_error))
		{
			g_set_error(error, WG_ERROR, WG_ERROR_TOOLCHAIN,
				"%s: cannot run '%s': %s",
				description,
				argv[0],
				spawn_error != NULL ? spawn_error->message : "unknown error");
			g_clear_error(&spawn_error);
			g_free(stdout_text);
			g_free(stderr_text);
			g_string_free(log, TRUE);
			return NULL;
		}

		if (stdout_text != NULL && stdout_text[0] != '\0')
			g_string_append(log, stdout_text);
		if (stderr_text != NULL && stderr_text[0] != '\0')
			g_string_append(log, stderr_text);
		g_free(stdout_text);
		g_free(stderr_text);

		if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
		{
			g_autofree gchar *tail = NULL;
			WgError code;

			tail = output_tail(log->str);
			code = g_str_has_prefix(description, "link ")
				? WG_ERROR_LINK
				: WG_ERROR_COMPILE;
			g_set_error(error, WG_ERROR, code,
				"%s failed\n%s", description, tail);
			g_string_free(log, TRUE);
			return NULL;
		}

		if (output != NULL && !g_file_test(output, G_FILE_TEST_EXISTS))
		{
			g_set_error(error, WG_ERROR, WG_ERROR_IO,
				"%s exited 0 but did not write '%s'",
				description, output);
			g_string_free(log, TRUE);
			return NULL;
		}
	}

	result = wg_build_result_new();
	for (i = 0; i < wg_plan_get_n_outputs(plan); i++)
		wg_build_result_add_output(result, wg_plan_get_output(plan, i));
	wg_build_result_set_log(result, log->str);
	g_string_free(log, TRUE);

	return g_steal_pointer(&result);
}

static void
wg_build_result_finalize(GObject *object)
{
	WgBuildResult *self;
	WgBuildResultPrivate *priv;

	self = WG_BUILD_RESULT(object);
	priv = wg_build_result_get_instance_private(self);

	g_clear_pointer(&priv->outputs, g_ptr_array_unref);
	g_free(priv->log);

	G_OBJECT_CLASS(wg_build_result_parent_class)->finalize(object);
}

static void
wg_build_result_class_init(WgBuildResultClass *klass)
{
	GObjectClass *object_class;

	object_class = G_OBJECT_CLASS(klass);
	object_class->finalize = wg_build_result_finalize;
}

static void
wg_build_result_init(WgBuildResult *self)
{
	WgBuildResultPrivate *priv;

	priv = wg_build_result_get_instance_private(self);
	priv->outputs = g_ptr_array_new_with_free_func(g_free);
	priv->log = g_strdup("");
}

WgBuildResult *
wg_build_result_new(void)
{
	return g_object_new(WG_TYPE_BUILD_RESULT, NULL);
}

void
wg_build_result_add_output(
	WgBuildResult *result,
	const gchar   *path
){
	WgBuildResultPrivate *priv;

	g_return_if_fail(WG_IS_BUILD_RESULT(result));
	g_return_if_fail(path != NULL);

	priv = wg_build_result_get_instance_private(result);
	g_ptr_array_add(priv->outputs, g_strdup(path));
}

void
wg_build_result_set_log(
	WgBuildResult *result,
	const gchar   *log
){
	WgBuildResultPrivate *priv;

	g_return_if_fail(WG_IS_BUILD_RESULT(result));

	priv = wg_build_result_get_instance_private(result);
	g_free(priv->log);
	priv->log = g_strdup(log != NULL ? log : "");
}

guint
wg_build_result_get_n_outputs(WgBuildResult *self)
{
	WgBuildResultPrivate *priv;

	g_return_val_if_fail(WG_IS_BUILD_RESULT(self), 0);
	priv = wg_build_result_get_instance_private(self);
	return priv->outputs->len;
}

const gchar *
wg_build_result_get_output(
	WgBuildResult *self,
	guint          index
){
	WgBuildResultPrivate *priv;

	g_return_val_if_fail(WG_IS_BUILD_RESULT(self), NULL);
	priv = wg_build_result_get_instance_private(self);

	if (index >= priv->outputs->len)
		return NULL;

	return (const gchar *)g_ptr_array_index(priv->outputs, index);
}

const gchar *
wg_build_result_get_log(WgBuildResult *self)
{
	WgBuildResultPrivate *priv;

	g_return_val_if_fail(WG_IS_BUILD_RESULT(self), NULL);
	priv = wg_build_result_get_instance_private(self);
	return priv->log;
}
