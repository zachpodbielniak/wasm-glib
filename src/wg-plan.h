/* wg-plan.h
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * The concrete compiler and linker commands a build will run.
 * Planning does not execute them and does not require the compiler
 * to be installed, so tests can assert the argv.
 */

#ifndef WG_PLAN_H
#define WG_PLAN_H

#if !defined(WASM_GLIB_INSIDE) && !defined(WASM_GLIB_COMPILATION)
#error "Only <wasm-glib.h> can be included directly."
#endif

#include <glib-object.h>

G_BEGIN_DECLS

#define WG_TYPE_COMMAND (wg_command_get_type())

/**
 * WgCommand:
 *
 * One argv vector plus a short description (`compile src/main.c`,
 * `link /path/app.wasm`). Reference counted.
 */
typedef struct _WgCommand WgCommand;

GType
wg_command_get_type(void) G_GNUC_CONST;

/**
 * wg_command_ref:
 * @command: a #WgCommand
 *
 * Returns: (transfer full): the same @command
 *
 * Since: 0.1
 */
WgCommand *
wg_command_ref(WgCommand *command);

/**
 * wg_command_unref:
 * @command: a #WgCommand
 *
 * Drops a reference.
 *
 * Since: 0.1
 */
void
wg_command_unref(WgCommand *command);

/**
 * wg_command_get_description:
 * @command: a #WgCommand
 *
 * Returns: (transfer none): the description
 *
 * Since: 0.1
 */
const gchar *
wg_command_get_description(WgCommand *command);

/**
 * wg_command_get_argv:
 * @command: a #WgCommand
 *
 * Returns: (transfer none) (array zero-terminated=1) (element-type utf8):
 *          the argv, including the program name. Never %NULL.
 *
 * Since: 0.1
 */
const gchar * const *
wg_command_get_argv(WgCommand *command);

#define WG_TYPE_PLAN (wg_plan_get_type())

G_DECLARE_FINAL_TYPE(WgPlan, wg_plan, WG, PLAN, GObject)

guint
wg_plan_get_n_commands(WgPlan *self);

/**
 * wg_plan_get_command:
 * @self: a #WgPlan
 * @index: position, starting at 0
 *
 * Returns: (transfer none) (nullable): the command, or %NULL
 *
 * Since: 0.1
 */
WgCommand *
wg_plan_get_command(
	WgPlan *self,
	guint   index
);

guint
wg_plan_get_n_outputs(WgPlan *self);

/**
 * wg_plan_get_output:
 * @self: a #WgPlan
 * @index: position, starting at 0
 *
 * Returns: (transfer none) (nullable): an absolute module path
 *
 * Since: 0.1
 */
const gchar *
wg_plan_get_output(
	WgPlan *self,
	guint   index
);

/**
 * wg_plan_to_yaml:
 * @self: a #WgPlan
 *
 * Renders the plan as YAML for `gwasm plan`. The text is the stable
 * machine output of that command.
 *
 * Returns: (transfer full): a newly allocated YAML document
 *
 * Since: 0.1
 */
gchar *
wg_plan_to_yaml(WgPlan *self);

G_END_DECLS

#endif /* WG_PLAN_H */
