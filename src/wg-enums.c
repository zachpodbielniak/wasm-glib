/* wg-enums.c
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Enum nicks are the wasm-spec.yaml vocabulary. Adding a value means
 * adding it here and documenting it in docs/wasm-spec.org.
 */

#include "wasm-glib.h"

G_DEFINE_ENUM_TYPE(WgRuntime, wg_runtime,
	G_DEFINE_ENUM_VALUE(WG_RUNTIME_WASI, "wasi"),
	G_DEFINE_ENUM_VALUE(WG_RUNTIME_EMSCRIPTEN, "emscripten"))

G_DEFINE_ENUM_TYPE(WgTargetKind, wg_target_kind,
	G_DEFINE_ENUM_VALUE(WG_TARGET_KIND_EXECUTABLE, "executable"),
	G_DEFINE_ENUM_VALUE(WG_TARGET_KIND_LIBRARY, "library"))

gboolean
wg_enum_from_nick(
	GType         type,
	const gchar  *nick,
	gint         *out_value,
	GError      **error
){
	GEnumClass *klass;
	GEnumValue *value;

	g_return_val_if_fail(G_TYPE_IS_ENUM(type), FALSE);
	g_return_val_if_fail(nick != NULL, FALSE);
	g_return_val_if_fail(out_value != NULL, FALSE);

	klass = g_type_class_ref(type);
	value = g_enum_get_value_by_nick(klass, nick);

	if (value == NULL)
	{
		g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
			"unknown value '%s' for %s",
			nick,
			g_type_name(type));
		g_type_class_unref(klass);
		return FALSE;
	}

	*out_value = value->value;
	g_type_class_unref(klass);
	return TRUE;
}

const gchar *
wg_enum_to_nick(
	GType type,
	gint  value
){
	GEnumClass *klass;
	GEnumValue *enum_value;
	const gchar *nick;

	g_return_val_if_fail(G_TYPE_IS_ENUM(type), NULL);

	klass = g_type_class_ref(type);
	enum_value = g_enum_get_value(klass, value);
	nick = enum_value != NULL ? enum_value->value_nick : NULL;
	g_type_class_unref(klass);
	return nick;
}
