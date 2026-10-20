/* wg-target.h
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * One link product inside a wasm spec: a set of sources that become
 * one WebAssembly module.
 */

#ifndef WG_TARGET_H
#define WG_TARGET_H

#if !defined(WASM_GLIB_INSIDE) && !defined(WASM_GLIB_COMPILATION)
#error "Only <wasm-glib.h> can be included directly."
#endif

#include <glib-object.h>
#include "wg-enums.h"

G_BEGIN_DECLS

#define WG_TYPE_TARGET (wg_target_get_type())

G_DECLARE_FINAL_TYPE(WgTarget, wg_target, WG, TARGET, GObject)

/**
 * wg_target_new:
 *
 * Creates an empty target. The name and sources are required before
 * a plan will accept it.
 *
 * Returns: (transfer full): a new #WgTarget
 *
 * Since: 0.1
 */
WgTarget *
wg_target_new(void);

const gchar *
wg_target_get_name(WgTarget *self);

void
wg_target_set_name(
	WgTarget    *self,
	const gchar *name
);

WgTargetKind
wg_target_get_kind(WgTarget *self);

void
wg_target_set_kind(
	WgTarget     *self,
	WgTargetKind  kind
);

/**
 * wg_target_get_sources:
 * @self: a #WgTarget
 *
 * Returns: (transfer none) (array zero-terminated=1) (element-type utf8):
 *          source paths. The array is owned by @self and is never %NULL.
 *
 * Since: 0.1
 */
const gchar * const *
wg_target_get_sources(WgTarget *self);

void
wg_target_set_sources(
	WgTarget             *self,
	const gchar * const  *sources
);

const gchar * const *
wg_target_get_includes(WgTarget *self);

void
wg_target_set_includes(
	WgTarget             *self,
	const gchar * const  *includes
);

const gchar * const *
wg_target_get_cflags(WgTarget *self);

void
wg_target_set_cflags(
	WgTarget             *self,
	const gchar * const  *cflags
);

const gchar * const *
wg_target_get_ldflags(WgTarget *self);

void
wg_target_set_ldflags(
	WgTarget             *self,
	const gchar * const  *ldflags
);

const gchar * const *
wg_target_get_packages(WgTarget *self);

void
wg_target_set_packages(
	WgTarget             *self,
	const gchar * const  *packages
);

const gchar * const *
wg_target_get_libs(WgTarget *self);

void
wg_target_set_libs(
	WgTarget             *self,
	const gchar * const  *libs
);

const gchar * const *
wg_target_get_exports(WgTarget *self);

void
wg_target_set_exports(
	WgTarget             *self,
	const gchar * const  *exports
);

G_END_DECLS

#endif /* WG_TARGET_H */
