/* wg-toolchain.h
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * The compiler and pkg-config that a spec asks the builder to run.
 * Empty strings are treated as "not set" so the builder can apply
 * the runtime's default.
 */

#ifndef WG_TOOLCHAIN_H
#define WG_TOOLCHAIN_H

#if !defined(WASM_GLIB_INSIDE) && !defined(WASM_GLIB_COMPILATION)
#error "Only <wasm-glib.h> can be included directly."
#endif

#include <glib-object.h>

G_BEGIN_DECLS

#define WG_TYPE_TOOLCHAIN (wg_toolchain_get_type())

G_DECLARE_FINAL_TYPE(WgToolchain, wg_toolchain, WG, TOOLCHAIN, GObject)

/**
 * wg_toolchain_new:
 *
 * Returns: (transfer full): a toolchain with no overrides
 *
 * Since: 0.1
 */
WgToolchain *
wg_toolchain_new(void);

const gchar *
wg_toolchain_get_cc(WgToolchain *self);

void
wg_toolchain_set_cc(
	WgToolchain *self,
	const gchar *cc
);

const gchar *
wg_toolchain_get_target(WgToolchain *self);

void
wg_toolchain_set_target(
	WgToolchain *self,
	const gchar *target
);

const gchar *
wg_toolchain_get_sysroot(WgToolchain *self);

void
wg_toolchain_set_sysroot(
	WgToolchain *self,
	const gchar *sysroot
);

const gchar *
wg_toolchain_get_pkg_config(WgToolchain *self);

void
wg_toolchain_set_pkg_config(
	WgToolchain *self,
	const gchar *pkg_config
);

const gchar *
wg_toolchain_get_pkg_config_path(WgToolchain *self);

void
wg_toolchain_set_pkg_config_path(
	WgToolchain *self,
	const gchar *pkg_config_path
);

const gchar *
wg_toolchain_get_pkg_config_sysroot(WgToolchain *self);

void
wg_toolchain_set_pkg_config_sysroot(
	WgToolchain *self,
	const gchar *pkg_config_sysroot
);

G_END_DECLS

#endif /* WG_TOOLCHAIN_H */
