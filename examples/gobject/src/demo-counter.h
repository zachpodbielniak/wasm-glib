/* demo-counter.h
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * A final GObject the emscripten example instantiates. The type is
 * registered with GObject, so linking this file pulls in libgobject
 * and libglib built for that runtime.
 */

#ifndef DEMO_COUNTER_H
#define DEMO_COUNTER_H

#include <glib-object.h>

G_BEGIN_DECLS

#define DEMO_TYPE_COUNTER (demo_counter_get_type())

G_DECLARE_FINAL_TYPE(DemoCounter, demo_counter, DEMO, COUNTER, GObject)

/**
 * demo_counter_new:
 *
 * Returns: (transfer full): a counter whose value is 0
 */
DemoCounter *
demo_counter_new(void);

/**
 * demo_counter_add:
 * @self: the counter
 * @delta: amount to add. Negative values subtract
 *
 * Adds @delta to the current value, notifies the `value` property,
 * and emits #DemoCounter::changed.
 *
 * Returns: the value after the addition
 */
gint
demo_counter_add(
	DemoCounter *self,
	gint         delta
);

/**
 * demo_counter_get_value:
 * @self: the counter
 *
 * Returns: the current value
 */
gint
demo_counter_get_value(
	DemoCounter *self
);

G_END_DECLS

#endif /* DEMO_COUNTER_H */
