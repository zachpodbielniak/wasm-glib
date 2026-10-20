/* wg-enums.h
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Enumerations whose nicks are the stable wasm-spec.yaml spellings.
 */

#ifndef WG_ENUMS_H
#define WG_ENUMS_H

#if !defined(WASM_GLIB_INSIDE) && !defined(WASM_GLIB_COMPILATION)
#error "Only <wasm-glib.h> can be included directly."
#endif

#include <glib-object.h>

G_BEGIN_DECLS

/**
 * WgRuntime:
 * @WG_RUNTIME_WASI: a WASI command (or reactor) module, run with wasmedge
 * @WG_RUNTIME_EMSCRIPTEN: a browser module driven by emcc
 *
 * Which toolchain shape `gwasm` emits. The nick (`wasi`, `emscripten`)
 * is what wasm-spec.yaml writes.
 */
typedef enum {
	WG_RUNTIME_WASI,
	WG_RUNTIME_EMSCRIPTEN
} WgRuntime;

#define WG_TYPE_RUNTIME (wg_runtime_get_type())

/**
 * wg_runtime_get_type:
 *
 * Returns: the #GType of #WgRuntime
 *
 * Since: 0.1
 */
GType
wg_runtime_get_type(void) G_GNUC_CONST;

/**
 * WgTargetKind:
 * @WG_TARGET_KIND_EXECUTABLE: a command module with a start function
 * @WG_TARGET_KIND_LIBRARY: a reactor / side module with no start function
 *
 * Nicks are `executable` and `library`.
 */
typedef enum {
	WG_TARGET_KIND_EXECUTABLE,
	WG_TARGET_KIND_LIBRARY
} WgTargetKind;

#define WG_TYPE_TARGET_KIND (wg_target_kind_get_type())

/**
 * wg_target_kind_get_type:
 *
 * Returns: the #GType of #WgTargetKind
 *
 * Since: 0.1
 */
GType
wg_target_kind_get_type(void) G_GNUC_CONST;

/**
 * wg_enum_from_nick:
 * @type: a registered enum #GType
 * @nick: the nick to look up
 * @out_value: (out): the enum value
 * @error: (nullable): return location for a #GError
 *
 * Resolves a wasm-spec.yaml string to an enum value.
 *
 * Returns: %TRUE if @nick is a known nick
 *
 * Since: 0.1
 */
gboolean
wg_enum_from_nick(
	GType         type,
	const gchar  *nick,
	gint         *out_value,
	GError      **error
);

/**
 * wg_enum_to_nick:
 * @type: a registered enum #GType
 * @value: the enum value
 *
 * Returns: (transfer none) (nullable): the nick, or %NULL
 *
 * Since: 0.1
 */
const gchar *
wg_enum_to_nick(
	GType type,
	gint  value
);

G_END_DECLS

#endif /* WG_ENUMS_H */
