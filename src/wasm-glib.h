/* wasm-glib.h
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Umbrella header for libwasm-glib. This is the only public header
 * callers should include.
 */

#ifndef WASM_GLIB_H
#define WASM_GLIB_H

#include <glib.h>
#include <glib-object.h>

#define WASM_GLIB_INSIDE

#include "wg-version.h"
#include "wg-error.h"
#include "wg-enums.h"
#include "wg-target.h"
#include "wg-toolchain.h"
#include "wg-spec.h"
#include "wg-plan.h"
#include "wg-builder.h"

#undef WASM_GLIB_INSIDE

#endif /* WASM_GLIB_H */
