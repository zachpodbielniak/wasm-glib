/* wg-internal.h
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Constructors used inside the library. Not installed and not scanned.
 */

#ifndef WG_INTERNAL_H
#define WG_INTERNAL_H

#include "wasm-glib.h"

G_BEGIN_DECLS

WgPlan *
wg_plan_new(void);

/*
 * argv is a NULL-terminated vector. The plan takes ownership of the
 * vector and of each string.
 */
void
wg_plan_add_command(
	WgPlan      *plan,
	const gchar *description,
	gchar      **argv
);

void
wg_plan_add_output(
	WgPlan      *plan,
	const gchar *path
);

WgBuildResult *
wg_build_result_new(void);

void
wg_build_result_add_output(
	WgBuildResult *result,
	const gchar   *path
);

void
wg_build_result_set_log(
	WgBuildResult *result,
	const gchar   *log
);

G_END_DECLS

#endif /* WG_INTERNAL_H */
