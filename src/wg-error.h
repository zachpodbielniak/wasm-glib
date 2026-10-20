/* wg-error.h
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Recoverable errors for spec loading, toolchain lookup, and builds.
 */

#ifndef WG_ERROR_H
#define WG_ERROR_H

#if !defined(WASM_GLIB_INSIDE) && !defined(WASM_GLIB_COMPILATION)
#error "Only <wasm-glib.h> can be included directly."
#endif

#include <glib.h>

G_BEGIN_DECLS

/**
 * WG_ERROR:
 *
 * Error domain for wasm-glib. Errors in this domain are #WgError values.
 */
#define WG_ERROR (wg_error_quark())

/**
 * WgError:
 * @WG_ERROR_SPEC: the wasm-spec.yaml document is missing or invalid
 * @WG_ERROR_TOOLCHAIN: the compiler or pkg-config could not be run
 * @WG_ERROR_COMPILE: a compile command exited non-zero
 * @WG_ERROR_LINK: a link command exited non-zero
 * @WG_ERROR_IO: a path could not be read or created
 *
 * Recoverable failures. Programming mistakes use g_return_if_fail().
 */
typedef enum {
	WG_ERROR_SPEC,
	WG_ERROR_TOOLCHAIN,
	WG_ERROR_COMPILE,
	WG_ERROR_LINK,
	WG_ERROR_IO
} WgError;

/**
 * wg_error_quark:
 *
 * Returns: the #WG_ERROR quark
 *
 * Since: 0.1
 */
GQuark
wg_error_quark(void);

G_END_DECLS

#endif /* WG_ERROR_H */
