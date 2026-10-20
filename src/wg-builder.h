/* wg-builder.h
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Turns a #WgSpec into a #WgPlan, then optionally runs that plan.
 */

#ifndef WG_BUILDER_H
#define WG_BUILDER_H

#if !defined(WASM_GLIB_INSIDE) && !defined(WASM_GLIB_COMPILATION)
#error "Only <wasm-glib.h> can be included directly."
#endif

#include <glib-object.h>
#include "wg-plan.h"
#include "wg-spec.h"

G_BEGIN_DECLS

#define WG_TYPE_BUILDER (wg_builder_get_type())

G_DECLARE_FINAL_TYPE(WgBuilder, wg_builder, WG, BUILDER, GObject)

/**
 * wg_builder_new:
 * @spec: (transfer none): the spec to build
 * @project_dir: directory relative paths in the spec are resolved against,
 *               normally the directory that contains wasm-spec.yaml
 *
 * Returns: (transfer full): a new #WgBuilder
 *
 * Since: 0.1
 */
WgBuilder *
wg_builder_new(
	WgSpec      *spec,
	const gchar *project_dir
);

/**
 * wg_builder_plan:
 * @self: a #WgBuilder
 * @error: (nullable): return location for a #GError
 *
 * Resolves paths, asks pkg-config for any listed packages, and returns
 * the commands a build would run. The compiler itself is not required
 * to exist. Source files are.
 *
 * Returns: (transfer full) (nullable): the plan, or %NULL on error
 *
 * Since: 0.1
 */
WgPlan *
wg_builder_plan(
	WgBuilder  *self,
	GError    **error
);

#define WG_TYPE_BUILD_RESULT (wg_build_result_get_type())

G_DECLARE_FINAL_TYPE(WgBuildResult, wg_build_result, WG, BUILD_RESULT, GObject)

/**
 * wg_builder_build:
 * @self: a #WgBuilder
 * @error: (nullable): return location for a #GError
 *
 * Plans, checks that the compiler exists, creates output directories,
 * and runs every command. On failure the error message includes the
 * tail of the compiler output. Partial files may already have been
 * written.
 *
 * Returns: (transfer full) (nullable): the result, or %NULL on error
 *
 * Since: 0.1
 */
WgBuildResult *
wg_builder_build(
	WgBuilder  *self,
	GError    **error
);

guint
wg_build_result_get_n_outputs(WgBuildResult *self);

/**
 * wg_build_result_get_output:
 * @self: a #WgBuildResult
 * @index: position, starting at 0
 *
 * Returns: (transfer none) (nullable): an absolute path that was linked
 *
 * Since: 0.1
 */
const gchar *
wg_build_result_get_output(
	WgBuildResult *self,
	guint          index
);

/**
 * wg_build_result_get_log:
 * @self: a #WgBuildResult
 *
 * Returns: (transfer none): combined compiler stdout and stderr
 *
 * Since: 0.1
 */
const gchar *
wg_build_result_get_log(WgBuildResult *self);

G_END_DECLS

#endif /* WG_BUILDER_H */
