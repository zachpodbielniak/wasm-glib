/* wg-error.c
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Error quark and the version query. The version string comes from
 * the generated header so the binary matches config.mk.
 */

#include "wasm-glib.h"

G_DEFINE_QUARK(wg-error-quark, wg_error)

const gchar *
wg_get_version(void)
{
	return WG_VERSION;
}
