/* wg-spec.h
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * The in-memory form of a wasm-spec.yaml file.
 */

#ifndef WG_SPEC_H
#define WG_SPEC_H

#if !defined(WASM_GLIB_INSIDE) && !defined(WASM_GLIB_COMPILATION)
#error "Only <wasm-glib.h> can be included directly."
#endif

#include <glib-object.h>
#include "wg-enums.h"
#include "wg-target.h"
#include "wg-toolchain.h"

G_BEGIN_DECLS

#define WG_TYPE_SPEC (wg_spec_get_type())

G_DECLARE_FINAL_TYPE(WgSpec, wg_spec, WG, SPEC, GObject)

/**
 * wg_spec_new:
 *
 * Creates a spec with the built-in defaults: runtime `wasi`, version
 * `0.0.0`, output directory `build/wasm`, and an empty toolchain.
 *
 * Returns: (transfer full): a new #WgSpec
 *
 * Since: 0.1
 */
WgSpec *
wg_spec_new(void);

/**
 * wg_spec_load_file:
 * @path: path to a wasm-spec.yaml file
 * @error: (nullable): return location for a #GError
 *
 * Parses and structurally validates @path. Source files are not
 * required to exist yet; #WgBuilder checks those when it plans.
 *
 * Returns: (transfer full) (nullable): the spec, or %NULL on error
 *
 * Since: 0.1
 */
WgSpec *
wg_spec_load_file(
	const gchar  *path,
	GError      **error
);

/**
 * wg_spec_load_data:
 * @data: YAML text
 * @length: length of @data, or -1 if NUL-terminated
 * @error: (nullable): return location for a #GError
 *
 * Returns: (transfer full) (nullable): the spec, or %NULL on error
 *
 * Since: 0.1
 */
WgSpec *
wg_spec_load_data(
	const gchar  *data,
	gssize        length,
	GError      **error
);

/**
 * wg_spec_validate:
 * @self: a #WgSpec
 * @error: (nullable): return location for a #GError
 *
 * Checks names, runtime, and that every target has at least one
 * source. Does not touch the filesystem.
 *
 * Returns: %TRUE if the spec is structurally valid
 *
 * Since: 0.1
 */
gboolean
wg_spec_validate(
	WgSpec  *self,
	GError **error
);

const gchar *
wg_spec_get_name(WgSpec *self);

void
wg_spec_set_name(
	WgSpec      *self,
	const gchar *name
);

const gchar *
wg_spec_get_version(WgSpec *self);

void
wg_spec_set_version(
	WgSpec      *self,
	const gchar *version
);

WgRuntime
wg_spec_get_runtime(WgSpec *self);

void
wg_spec_set_runtime(
	WgSpec    *self,
	WgRuntime  runtime
);

const gchar *
wg_spec_get_output_directory(WgSpec *self);

void
wg_spec_set_output_directory(
	WgSpec      *self,
	const gchar *directory
);

const gchar *
wg_spec_get_module(WgSpec *self);

void
wg_spec_set_module(
	WgSpec      *self,
	const gchar *module
);

const gchar * const *
wg_spec_get_cflags(WgSpec *self);

void
wg_spec_set_cflags(
	WgSpec               *self,
	const gchar * const  *cflags
);

const gchar * const *
wg_spec_get_includes(WgSpec *self);

void
wg_spec_set_includes(
	WgSpec               *self,
	const gchar * const  *includes
);

const gchar * const *
wg_spec_get_ldflags(WgSpec *self);

void
wg_spec_set_ldflags(
	WgSpec               *self,
	const gchar * const  *ldflags
);

const gchar * const *
wg_spec_get_packages(WgSpec *self);

void
wg_spec_set_packages(
	WgSpec               *self,
	const gchar * const  *packages
);

/**
 * wg_spec_get_toolchain:
 * @self: a #WgSpec
 *
 * Returns: (transfer none): the toolchain. Never %NULL.
 *
 * Since: 0.1
 */
WgToolchain *
wg_spec_get_toolchain(WgSpec *self);

/**
 * wg_spec_add_target:
 * @self: a #WgSpec
 * @target: (transfer none): the target to add
 *
 * Takes a reference on @target.
 *
 * Since: 0.1
 */
void
wg_spec_add_target(
	WgSpec   *self,
	WgTarget *target
);

guint
wg_spec_get_n_targets(WgSpec *self);

/**
 * wg_spec_get_target:
 * @self: a #WgSpec
 * @index: position, starting at 0
 *
 * Returns: (transfer none) (nullable): the target, or %NULL
 *
 * Since: 0.1
 */
WgTarget *
wg_spec_get_target(
	WgSpec *self,
	guint   index
);

G_END_DECLS

#endif /* WG_SPEC_H */
