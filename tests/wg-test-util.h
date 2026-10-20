/* wg-test-util.h
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Helpers shared by the hermetic suite. Not part of the library.
 */

#ifndef WG_TEST_UTIL_H
#define WG_TEST_UTIL_H

#include "wasm-glib.h"

#include <glib/gstdio.h>

G_GNUC_UNUSED static void
wg_test_rm_rf(const gchar *path)
{
	GDir *dir;
	const gchar *name;

	dir = g_dir_open(path, 0, NULL);
	if (dir == NULL)
	{
		g_unlink(path);
		return;
	}

	while ((name = g_dir_read_name(dir)) != NULL)
	{
		gchar *child;

		child = g_build_filename(path, name, NULL);
		if (g_file_test(child, G_FILE_TEST_IS_DIR) &&
			!g_file_test(child, G_FILE_TEST_IS_SYMLINK))
			wg_test_rm_rf(child);
		else
			g_unlink(child);
		g_free(child);
	}

	g_dir_close(dir);
	g_rmdir(path);
}

G_GNUC_UNUSED static gboolean
wg_test_argv_has(
	WgCommand   *command,
	const gchar *needle
){
	const gchar * const *argv;
	guint i;

	argv = wg_command_get_argv(command);
	for (i = 0; argv[i] != NULL; i++)
	{
		if (g_strcmp0(argv[i], needle) == 0)
			return TRUE;
	}
	return FALSE;
}

G_GNUC_UNUSED static WgCommand *
wg_test_find_command(
	WgPlan      *plan,
	const gchar *prefix
){
	guint i;

	for (i = 0; i < wg_plan_get_n_commands(plan); i++)
	{
		WgCommand *command;

		command = wg_plan_get_command(plan, i);
		if (g_str_has_prefix(wg_command_get_description(command), prefix))
			return command;
	}
	return NULL;
}

G_GNUC_UNUSED static gboolean
wg_test_write_executable(
	const gchar  *path,
	const gchar  *text,
	GError      **error
){
	if (!g_file_set_contents(path, text, -1, error))
		return FALSE;
	if (g_chmod(path, 0755) != 0)
	{
		g_set_error(error, WG_ERROR, WG_ERROR_IO,
			"cannot chmod '%s'", path);
		return FALSE;
	}
	return TRUE;
}

#endif /* WG_TEST_UTIL_H */
