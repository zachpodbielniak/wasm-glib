/* wg-plan.c
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * A plan is the build, written down. gwasm plan prints wg_plan_to_yaml()
 * and nothing else, so the YAML here is the command's contract.
 */

#include "wasm-glib.h"
#include "wg-internal.h"

struct _WgCommand {
	volatile gint  ref_count;
	gchar         *description;
	gchar        **argv;
};

G_DEFINE_BOXED_TYPE(
	WgCommand,
	wg_command,
	wg_command_ref,
	wg_command_unref)

struct _WgPlan {
	GObject parent_instance;
};

typedef struct {
	GPtrArray *commands;
	GPtrArray *outputs;
} WgPlanPrivate;

G_DEFINE_TYPE_WITH_PRIVATE(WgPlan, wg_plan, G_TYPE_OBJECT)

static gchar *
yaml_escape(const gchar *text)
{
	GString *out;
	const gchar *cursor;

	out = g_string_new("");

	if (text == NULL)
		return g_string_free(out, FALSE);

	for (cursor = text; *cursor != '\0'; cursor++)
	{
		if (*cursor == '\\' || *cursor == '"')
			g_string_append_c(out, '\\');
		if (*cursor == '\n')
		{
			g_string_append(out, "\\n");
			continue;
		}
		g_string_append_c(out, *cursor);
	}

	return g_string_free(out, FALSE);
}

static void
wg_plan_finalize(GObject *object)
{
	WgPlan *self;
	WgPlanPrivate *priv;

	self = WG_PLAN(object);
	priv = wg_plan_get_instance_private(self);

	g_clear_pointer(&priv->commands, g_ptr_array_unref);
	g_clear_pointer(&priv->outputs, g_ptr_array_unref);

	G_OBJECT_CLASS(wg_plan_parent_class)->finalize(object);
}

static void
wg_plan_class_init(WgPlanClass *klass)
{
	GObjectClass *object_class;

	object_class = G_OBJECT_CLASS(klass);
	object_class->finalize = wg_plan_finalize;
}

static void
wg_plan_init(WgPlan *self)
{
	WgPlanPrivate *priv;

	priv = wg_plan_get_instance_private(self);
	priv->commands = g_ptr_array_new_with_free_func(
		(GDestroyNotify)wg_command_unref);
	priv->outputs = g_ptr_array_new_with_free_func(g_free);
}

WgCommand *
wg_command_ref(WgCommand *command)
{
	g_return_val_if_fail(command != NULL, NULL);
	g_atomic_int_inc(&command->ref_count);
	return command;
}

void
wg_command_unref(WgCommand *command)
{
	if (command == NULL)
		return;

	if (!g_atomic_int_dec_and_test(&command->ref_count))
		return;

	g_free(command->description);
	g_strfreev(command->argv);
	g_free(command);
}

const gchar *
wg_command_get_description(WgCommand *command)
{
	g_return_val_if_fail(command != NULL, NULL);
	return command->description;
}

const gchar * const *
wg_command_get_argv(WgCommand *command)
{
	g_return_val_if_fail(command != NULL, NULL);
	return (const gchar * const *)command->argv;
}

WgPlan *
wg_plan_new(void)
{
	return g_object_new(WG_TYPE_PLAN, NULL);
}

void
wg_plan_add_command(
	WgPlan      *plan,
	const gchar *description,
	gchar      **argv
){
	WgPlanPrivate *priv;
	WgCommand *command;

	g_return_if_fail(WG_IS_PLAN(plan));
	g_return_if_fail(description != NULL);
	g_return_if_fail(argv != NULL);

	priv = wg_plan_get_instance_private(plan);
	command = g_new0(WgCommand, 1);
	command->ref_count = 1;
	command->description = g_strdup(description);
	command->argv = argv;
	g_ptr_array_add(priv->commands, command);
}

void
wg_plan_add_output(
	WgPlan      *plan,
	const gchar *path
){
	WgPlanPrivate *priv;

	g_return_if_fail(WG_IS_PLAN(plan));
	g_return_if_fail(path != NULL);

	priv = wg_plan_get_instance_private(plan);
	g_ptr_array_add(priv->outputs, g_strdup(path));
}

guint
wg_plan_get_n_commands(WgPlan *self)
{
	WgPlanPrivate *priv;

	g_return_val_if_fail(WG_IS_PLAN(self), 0);
	priv = wg_plan_get_instance_private(self);
	return priv->commands->len;
}

WgCommand *
wg_plan_get_command(
	WgPlan *self,
	guint   index
){
	WgPlanPrivate *priv;

	g_return_val_if_fail(WG_IS_PLAN(self), NULL);
	priv = wg_plan_get_instance_private(self);

	if (index >= priv->commands->len)
		return NULL;

	return (WgCommand *)g_ptr_array_index(priv->commands, index);
}

guint
wg_plan_get_n_outputs(WgPlan *self)
{
	WgPlanPrivate *priv;

	g_return_val_if_fail(WG_IS_PLAN(self), 0);
	priv = wg_plan_get_instance_private(self);
	return priv->outputs->len;
}

const gchar *
wg_plan_get_output(
	WgPlan *self,
	guint   index
){
	WgPlanPrivate *priv;

	g_return_val_if_fail(WG_IS_PLAN(self), NULL);
	priv = wg_plan_get_instance_private(self);

	if (index >= priv->outputs->len)
		return NULL;

	return (const gchar *)g_ptr_array_index(priv->outputs, index);
}

gchar *
wg_plan_to_yaml(WgPlan *self)
{
	WgPlanPrivate *priv;
	GString *text;
	guint i;

	g_return_val_if_fail(WG_IS_PLAN(self), NULL);

	priv = wg_plan_get_instance_private(self);
	text = g_string_new("outputs:\n");

	for (i = 0; i < priv->outputs->len; i++)
	{
		g_autofree gchar *escaped = NULL;
		const gchar *path;

		path = (const gchar *)g_ptr_array_index(priv->outputs, i);
		escaped = yaml_escape(path);
		g_string_append_printf(text, "  - \"%s\"\n", escaped);
	}

	g_string_append(text, "commands:\n");

	for (i = 0; i < priv->commands->len; i++)
	{
		WgCommand *command;
		const gchar * const *argv;
		g_autofree gchar *escaped = NULL;
		guint arg;

		command = (WgCommand *)g_ptr_array_index(priv->commands, i);
		escaped = yaml_escape(command->description);
		g_string_append_printf(text, "  - description: \"%s\"\n", escaped);
		g_string_append(text, "    argv:\n");

		argv = (const gchar * const *)command->argv;
		for (arg = 0; argv[arg] != NULL; arg++)
		{
			g_autofree gchar *arg_escaped = NULL;

			arg_escaped = yaml_escape(argv[arg]);
			g_string_append_printf(text, "      - \"%s\"\n", arg_escaped);
		}
	}

	return g_string_free(text, FALSE);
}
