/* test-cli.c
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Drives the gwasm binary. WG_GWASM is set by `make tests`.
 */

#include "wasm-glib.h"
#include "wg-test-util.h"

#include <string.h>
#include <sys/wait.h>

static const gchar *
gwasm_path(void)
{
	return g_getenv("WG_GWASM");
}

static gchar **
spawn_env(const gchar * const *extra)
{
	gchar **env;
	guint i;

	/* Drop the developer's WASI_SYSROOT so plan output stays hermetic. */
	env = g_get_environ();
	env = g_environ_unsetenv(env, "WASI_SYSROOT");

	if (extra == NULL)
		return env;

	for (i = 0; extra[i] != NULL; i++)
	{
		gchar *key;
		const gchar *eq;

		eq = strchr(extra[i], '=');
		if (eq == NULL)
			continue;
		key = g_strndup(extra[i], (gsize)(eq - extra[i]));
		env = g_environ_setenv(env, key, eq + 1, TRUE);
		g_free(key);
	}

	return env;
}

static gboolean
run_gwasm_env(
	const gchar * const  *args,
	const gchar * const  *extra_env,
	gchar               **stdout_text,
	gchar               **stderr_text,
	gint                 *exit_code,
	GError              **error
){
	GPtrArray *argv;
	gchar **stolen;
	gchar **env;
	gint status;
	guint i;

	if (gwasm_path() == NULL)
	{
		g_set_error(error, WG_ERROR, WG_ERROR_TOOLCHAIN,
			"WG_GWASM is not set");
		return FALSE;
	}

	argv = g_ptr_array_new_with_free_func(g_free);
	g_ptr_array_add(argv, g_strdup(gwasm_path()));
	for (i = 0; args[i] != NULL; i++)
		g_ptr_array_add(argv, g_strdup(args[i]));
	g_ptr_array_add(argv, NULL);
	stolen = (gchar **)g_ptr_array_free(argv, FALSE);
	env = spawn_env(extra_env);

	status = 0;
	if (!g_spawn_sync(NULL, stolen, env, 0, NULL, NULL,
		stdout_text, stderr_text, &status, error))
	{
		g_strfreev(stolen);
		g_strfreev(env);
		return FALSE;
	}

	g_strfreev(stolen);
	g_strfreev(env);

	if (!WIFEXITED(status))
	{
		g_set_error(error, WG_ERROR, WG_ERROR_TOOLCHAIN,
			"gwasm did not exit");
		return FALSE;
	}

	*exit_code = WEXITSTATUS(status);
	return TRUE;
}

static gboolean
run_gwasm(
	const gchar * const *args,
	gchar **stdout_text,
	gchar **stderr_text,
	gint *exit_code,
	GError **error
){
	return run_gwasm_env(args, NULL, stdout_text, stderr_text,
		exit_code, error);
}

static gboolean
skip_without_binary(void)
{
	if (gwasm_path() == NULL)
	{
		g_test_skip("WG_GWASM is not set");
		return TRUE;
	}
	return FALSE;
}

static void
test_cli_help(void)
{
	const gchar *args[] = { "--help", NULL };
	g_autofree gchar *stdout_text = NULL;
	g_autofree gchar *stderr_text = NULL;
	g_autoptr(GError) error = NULL;
	gint code;

	if (skip_without_binary())
		return;

	g_assert_true(run_gwasm(args, &stdout_text, &stderr_text, &code, &error));
	g_assert_no_error(error);
	g_assert_cmpint(code, ==, 0);
	g_assert_nonnull(strstr(stdout_text, "Examples:"));
	g_assert_nonnull(strstr(stdout_text, "gwasm init ."));
	g_assert_nonnull(strstr(stdout_text, "--container"));
}

static void
test_cli_version(void)
{
	const gchar *args[] = { "--version", NULL };
	g_autofree gchar *stdout_text = NULL;
	g_autofree gchar *stderr_text = NULL;
	g_autoptr(GError) error = NULL;
	gint code;

	if (skip_without_binary())
		return;

	g_assert_true(run_gwasm(args, &stdout_text, &stderr_text, &code, &error));
	g_assert_no_error(error);
	g_assert_cmpint(code, ==, 0);
	g_assert_cmpstr(stdout_text, ==, "gwasm " WG_VERSION "\n");
}

static void
test_cli_license(void)
{
	const gchar *args[] = { "--license", NULL };
	g_autofree gchar *stdout_text = NULL;
	g_autofree gchar *stderr_text = NULL;
	g_autoptr(GError) error = NULL;
	gint code;

	if (skip_without_binary())
		return;

	g_assert_true(run_gwasm(args, &stdout_text, &stderr_text, &code, &error));
	g_assert_no_error(error);
	g_assert_cmpint(code, ==, 0);
	g_assert_nonnull(strstr(stdout_text, "AGPL-3.0-or-later"));
	g_assert_nonnull(strstr(stdout_text, "GNU Affero General Public License"));
}

static void
test_cli_unknown(void)
{
	const gchar *args[] = { "nope", NULL };
	g_autofree gchar *stdout_text = NULL;
	g_autofree gchar *stderr_text = NULL;
	g_autoptr(GError) error = NULL;
	gint code;

	if (skip_without_binary())
		return;

	g_assert_true(run_gwasm(args, &stdout_text, &stderr_text, &code, &error));
	g_assert_no_error(error);
	g_assert_cmpint(code, ==, 1);
	g_assert_nonnull(strstr(stderr_text, "unknown command"));
}

static void
test_cli_init_and_plan(void)
{
	const gchar *init_args[] = { "init", NULL, NULL };
	const gchar *plan_args[] = { "plan", NULL, NULL };
	g_autofree gchar *dir = NULL;
	g_autofree gchar *spec_path = NULL;
	g_autofree gchar *main_path = NULL;
	g_autofree gchar *stdout_text = NULL;
	g_autofree gchar *stderr_text = NULL;
	g_autofree gchar *plan_out = NULL;
	g_autofree gchar *plan_err = NULL;
	g_autoptr(GError) error = NULL;
	gint code;

	if (skip_without_binary())
		return;

	dir = g_dir_make_tmp("wg-cli-XXXXXX", &error);
	g_assert_no_error(error);

	init_args[1] = dir;
	g_assert_true(run_gwasm(init_args, &stdout_text, &stderr_text, &code, &error));
	g_assert_no_error(error);
	g_assert_cmpint(code, ==, 0);
	spec_path = g_build_filename(dir, "wasm-spec.yaml", NULL);
	main_path = g_build_filename(dir, "src", "main.c", NULL);
	g_assert_true(g_file_test(spec_path, G_FILE_TEST_IS_REGULAR));
	g_assert_true(g_file_test(main_path, G_FILE_TEST_IS_REGULAR));

	plan_args[1] = spec_path;
	g_assert_true(run_gwasm(plan_args, &plan_out, &plan_err, &code, &error));
	g_assert_no_error(error);
	g_assert_cmpint(code, ==, 0);
	g_assert_nonnull(strstr(plan_out, "--target=wasm32-wasi"));
	g_assert_nonnull(strstr(plan_out, "hello.wasm"));
	g_assert_null(strstr(plan_out, "--sysroot="));

	wg_test_rm_rf(dir);
}

static const gchar fake_podman[] =
	"#!/bin/bash\n"
	"if [[ -z ${GWASM_FAKE_PODMAN_LOG:-} ]]; then\n"
	"    echo 'GWASM_FAKE_PODMAN_LOG is not set' >&2\n"
	"    exit 1\n"
	"fi\n"
	"printf '%s\\n' \"$@\" > \"${GWASM_FAKE_PODMAN_LOG}\"\n"
	"exit 0\n";

static gboolean
log_has_line(
	const gchar *log,
	const gchar *line
){
	gchar **lines;
	guint i;
	gboolean found;

	lines = g_strsplit(log, "\n", -1);
	found = FALSE;
	for (i = 0; lines[i] != NULL; i++)
	{
		if (g_strcmp0(lines[i], line) == 0)
		{
			found = TRUE;
			break;
		}
	}
	g_strfreev(lines);
	return found;
}

static gchar *
log_after(
	const gchar *log,
	const gchar *flag
){
	gchar **lines;
	guint i;
	gchar *value;

	lines = g_strsplit(log, "\n", -1);
	value = NULL;
	for (i = 0; lines[i] != NULL; i++)
	{
		if (g_strcmp0(lines[i], flag) == 0 && lines[i + 1] != NULL)
		{
			value = g_strdup(lines[i + 1]);
			break;
		}
	}
	g_strfreev(lines);
	return value;
}

static void
test_cli_container_version_skips_podman(void)
{
	const gchar *args[] = { "--container", "--version", NULL };
	gchar *env[] = { NULL, NULL };
	g_autofree gchar *dir = NULL;
	g_autofree gchar *stdout_text = NULL;
	g_autofree gchar *stderr_text = NULL;
	g_autoptr(GError) error = NULL;
	gint code;

	if (skip_without_binary())
		return;

	dir = g_dir_make_tmp("wg-cli-nopath-XXXXXX", &error);
	g_assert_no_error(error);
	env[0] = g_strdup_printf("PATH=%s", dir);

	g_assert_true(run_gwasm_env(args, (const gchar * const *)env,
		&stdout_text, &stderr_text, &code, &error));
	g_assert_no_error(error);
	g_assert_cmpint(code, ==, 0);
	g_assert_cmpstr(stdout_text, ==, "gwasm " WG_VERSION "\n");

	g_free(env[0]);
	wg_test_rm_rf(dir);
}

static void
test_cli_container_missing_podman(void)
{
	const gchar *args[] = { "--container", "plan", NULL };
	gchar *env[] = { NULL, NULL };
	g_autofree gchar *dir = NULL;
	g_autofree gchar *stdout_text = NULL;
	g_autofree gchar *stderr_text = NULL;
	g_autoptr(GError) error = NULL;
	gint code;

	if (skip_without_binary())
		return;

	dir = g_dir_make_tmp("wg-cli-nopodman-XXXXXX", &error);
	g_assert_no_error(error);
	env[0] = g_strdup_printf("PATH=%s", dir);

	g_assert_true(run_gwasm_env(args, (const gchar * const *)env,
		&stdout_text, &stderr_text, &code, &error));
	g_assert_no_error(error);
	g_assert_cmpint(code, ==, 2);
	g_assert_nonnull(strstr(stderr_text, "podman"));

	g_free(env[0]);
	wg_test_rm_rf(dir);
}

static void
test_cli_container_plan(void)
{
	const gchar *args[] = { "--container", "-C", NULL, "plan", NULL };
	gchar *env[] = { NULL, NULL, NULL };
	g_autofree gchar *dir = NULL;
	g_autofree gchar *bindir = NULL;
	g_autofree gchar *script = NULL;
	g_autofree gchar *log_path = NULL;
	g_autofree gchar *log = NULL;
	g_autofree gchar *workdir = NULL;
	g_autofree gchar *work_base = NULL;
	g_autofree gchar *dir_base = NULL;
	g_autofree gchar *mount = NULL;
	g_autofree gchar *image = NULL;
	g_autofree gchar *stdout_text = NULL;
	g_autofree gchar *stderr_text = NULL;
	g_autoptr(GError) error = NULL;
	gint code;

	if (skip_without_binary())
		return;

	dir = g_dir_make_tmp("wg-cli-podman-XXXXXX", &error);
	g_assert_no_error(error);
	bindir = g_build_filename(dir, "bin", NULL);
	script = g_build_filename(bindir, "podman", NULL);
	log_path = g_build_filename(dir, "podman.log", NULL);
	g_assert_cmpint(g_mkdir_with_parents(bindir, 0700), ==, 0);
	g_assert_true(wg_test_write_executable(script, fake_podman, &error));
	g_assert_no_error(error);

	args[2] = dir;
	env[0] = g_strdup_printf("PATH=%s", bindir);
	env[1] = g_strdup_printf("GWASM_FAKE_PODMAN_LOG=%s", log_path);

	g_assert_true(run_gwasm_env(args, (const gchar * const *)env,
		&stdout_text, &stderr_text, &code, &error));
	g_assert_no_error(error);
	g_assert_cmpint(code, ==, 0);
	g_assert_true(g_file_get_contents(log_path, &log, NULL, &error));
	g_assert_no_error(error);

	g_assert_true(log_has_line(log, "run"));
	g_assert_true(log_has_line(log, "--rm"));
	g_assert_true(log_has_line(log, "plan"));
	g_assert_true(log_has_line(log, "wasm-spec.yaml"));
	g_assert_null(strstr(log, "--container"));

	image = g_strdup_printf("quay.io/zachpodbielniak/wasm-glib:%s", WG_VERSION);
	g_assert_true(log_has_line(log, image));

	workdir = log_after(log, "-w");
	g_assert_nonnull(workdir);
	work_base = g_path_get_basename(workdir);
	dir_base = g_path_get_basename(dir);
	g_assert_cmpstr(work_base, ==, dir_base);
	mount = g_strdup_printf("%s:%s:Z", workdir, workdir);
	g_assert_true(log_has_line(log, mount));

	g_free(env[0]);
	g_free(env[1]);
	wg_test_rm_rf(dir);
}

static void
test_cli_container_forwards_overrides(void)
{
	const gchar *args[] = {
		"--container",
		"--container-image", "example.com/wasm:9",
		"--cc", "clang",
		"-o", NULL,
		"--sysroot", NULL,
		"-C", NULL,
		"build",
		"wasm-spec.yaml",
		NULL
	};
	gchar *env[] = { NULL, NULL, NULL };
	g_autofree gchar *dir = NULL;
	g_autofree gchar *out = NULL;
	g_autofree gchar *sysroot = NULL;
	g_autofree gchar *bindir = NULL;
	g_autofree gchar *script = NULL;
	g_autofree gchar *log_path = NULL;
	g_autofree gchar *log = NULL;
	g_autofree gchar *out_mount = NULL;
	g_autofree gchar *sys_mount = NULL;
	g_autofree gchar *stdout_text = NULL;
	g_autofree gchar *stderr_text = NULL;
	g_autoptr(GError) error = NULL;
	gint code;

	if (skip_without_binary())
		return;

	dir = g_dir_make_tmp("wg-cli-fwd-XXXXXX", &error);
	g_assert_no_error(error);
	out = g_dir_make_tmp("wg-cli-out-XXXXXX", &error);
	g_assert_no_error(error);
	sysroot = g_dir_make_tmp("wg-cli-sysroot-XXXXXX", &error);
	g_assert_no_error(error);
	bindir = g_build_filename(dir, "bin", NULL);
	script = g_build_filename(bindir, "podman", NULL);
	log_path = g_build_filename(dir, "podman.log", NULL);
	g_assert_cmpint(g_mkdir_with_parents(bindir, 0700), ==, 0);
	g_assert_true(wg_test_write_executable(script, fake_podman, &error));
	g_assert_no_error(error);

	args[6] = out;
	args[8] = sysroot;
	args[10] = dir;
	env[0] = g_strdup_printf("PATH=%s", bindir);
	env[1] = g_strdup_printf("GWASM_FAKE_PODMAN_LOG=%s", log_path);

	g_assert_true(run_gwasm_env(args, (const gchar * const *)env,
		&stdout_text, &stderr_text, &code, &error));
	g_assert_no_error(error);
	g_assert_cmpint(code, ==, 0);
	g_assert_true(g_file_get_contents(log_path, &log, NULL, &error));
	g_assert_no_error(error);

	g_assert_true(log_has_line(log, "example.com/wasm:9"));
	g_assert_true(log_has_line(log, "build"));
	g_assert_true(log_has_line(log, "wasm-spec.yaml"));
	g_assert_true(log_has_line(log, "--cc"));
	g_assert_true(log_has_line(log, "clang"));
	g_assert_true(log_has_line(log, "-o"));
	g_assert_true(log_has_line(log, out));
	g_assert_true(log_has_line(log, "--sysroot"));
	g_assert_true(log_has_line(log, sysroot));
	g_assert_null(strstr(log, "--container"));
	out_mount = g_strdup_printf("%s:%s:Z", out, out);
	sys_mount = g_strdup_printf("%s:%s:ro,Z", sysroot, sysroot);
	g_assert_true(log_has_line(log, out_mount));
	g_assert_true(log_has_line(log, sys_mount));

	g_free(env[0]);
	g_free(env[1]);
	wg_test_rm_rf(dir);
	wg_test_rm_rf(out);
	wg_test_rm_rf(sysroot);
}

static void
test_cli_container_skips_usr_sysroot(void)
{
	const gchar *args[] = {
		"--container", "--sysroot", "/usr/wasm32-wasi", "plan", NULL
	};
	gchar *env[] = { NULL, NULL, NULL };
	g_autofree gchar *dir = NULL;
	g_autofree gchar *bindir = NULL;
	g_autofree gchar *script = NULL;
	g_autofree gchar *log_path = NULL;
	g_autofree gchar *log = NULL;
	g_autofree gchar *stdout_text = NULL;
	g_autofree gchar *stderr_text = NULL;
	g_autoptr(GError) error = NULL;
	gint code;

	if (skip_without_binary())
		return;

	dir = g_dir_make_tmp("wg-cli-usr-XXXXXX", &error);
	g_assert_no_error(error);
	bindir = g_build_filename(dir, "bin", NULL);
	script = g_build_filename(bindir, "podman", NULL);
	log_path = g_build_filename(dir, "podman.log", NULL);
	g_assert_cmpint(g_mkdir_with_parents(bindir, 0700), ==, 0);
	g_assert_true(wg_test_write_executable(script, fake_podman, &error));
	g_assert_no_error(error);

	env[0] = g_strdup_printf("PATH=%s", bindir);
	env[1] = g_strdup_printf("GWASM_FAKE_PODMAN_LOG=%s", log_path);

	g_assert_true(run_gwasm_env(args, (const gchar * const *)env,
		&stdout_text, &stderr_text, &code, &error));
	g_assert_no_error(error);
	g_assert_cmpint(code, ==, 0);
	g_assert_true(g_file_get_contents(log_path, &log, NULL, &error));
	g_assert_no_error(error);
	g_assert_true(log_has_line(log, "--sysroot"));
	g_assert_true(log_has_line(log, "/usr/wasm32-wasi"));
	g_assert_null(strstr(log, "/usr/wasm32-wasi:/usr/wasm32-wasi"));

	g_free(env[0]);
	g_free(env[1]);
	wg_test_rm_rf(dir);
}

int
main(
	int   argc,
	char **argv
){
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);

	g_test_add_func("/cli/help", test_cli_help);
	g_test_add_func("/cli/version", test_cli_version);
	g_test_add_func("/cli/license", test_cli_license);
	g_test_add_func("/cli/unknown", test_cli_unknown);
	g_test_add_func("/cli/init-and-plan", test_cli_init_and_plan);
	g_test_add_func("/cli/container-version-skips-podman",
		test_cli_container_version_skips_podman);
	g_test_add_func("/cli/container-missing-podman",
		test_cli_container_missing_podman);
	g_test_add_func("/cli/container-plan", test_cli_container_plan);
	g_test_add_func("/cli/container-forwards",
		test_cli_container_forwards_overrides);
	g_test_add_func("/cli/container-skips-usr-sysroot",
		test_cli_container_skips_usr_sysroot);

	return g_test_run();
}
