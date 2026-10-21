/* main.c
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Instantiates DemoCounter, connects to its signal, and prints the
 * type name plus the value. A successful run means GLib allocated the
 * string and GObject registered the type inside the wasm module.
 */

#include "demo-counter.h"

static void
on_changed(
	DemoCounter *counter,
	gint         value,
	gpointer     user_data
){
	(void)counter;
	(void)user_data;

	g_print("changed %d\n", value);
}

int
main(
	int    argc,
	char **argv
){
	g_autoptr(DemoCounter) counter = NULL;
	g_autofree gchar *label = NULL;
	gint value;

	(void)argc;
	(void)argv;

	counter = demo_counter_new();
	g_signal_connect(counter, "changed", G_CALLBACK(on_changed), NULL);
	value = demo_counter_add(counter, 41);
	label = g_strdup_printf("%s=%d", G_OBJECT_TYPE_NAME(counter), value);
	g_print("%s\n", label);

	if (value != 41)
		return 1;
	return 0;
}
