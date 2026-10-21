/* demo-counter.c
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Final GObject. The value lives on the instance. `changed` is emitted
 * after the property notification so a handler sees the new value.
 */

#include "demo-counter.h"

struct _DemoCounter {
	GObject parent_instance;
	gint value;
};

/*
 * This GLib's G_DEFINE_TYPE leaves the generated class_data argument
 * unused. The pragma covers that macro only. A cast of our own init
 * function to GClassInitFunc is a wasm function-pointer mismatch.
 */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
G_DEFINE_TYPE(DemoCounter, demo_counter, G_TYPE_OBJECT)
#pragma GCC diagnostic pop

enum {
	PROP_0,
	PROP_VALUE,
	N_PROPERTIES
};

enum {
	SIGNAL_CHANGED,
	N_SIGNALS
};

static GParamSpec *properties[N_PROPERTIES];
static guint signals[N_SIGNALS];

static void
demo_counter_get_property(
	GObject    *object,
	guint       property_id,
	GValue     *value,
	GParamSpec *pspec
){
	DemoCounter *self;

	self = DEMO_COUNTER(object);

	switch (property_id)
	{
	case PROP_VALUE:
		g_value_set_int(value, self->value);
		break;
	default:
		G_OBJECT_WARN_INVALID_PROPERTY_ID(object, property_id, pspec);
		break;
	}
}

static void
demo_counter_class_init(
	DemoCounterClass *klass
){
	GObjectClass *object_class;

	object_class = G_OBJECT_CLASS(klass);
	object_class->get_property = demo_counter_get_property;
	/* The macro sets this and then never reads it. */
	(void)demo_counter_parent_class;

	/*
	 * Readable only. demo_counter_add() is the writer, so a binding
	 * cannot store a stale value through the property.
	 */
	properties[PROP_VALUE] = g_param_spec_int(
		"value", "value",
		"Current counter value",
		G_MININT, G_MAXINT, 0,
		G_PARAM_READABLE | G_PARAM_STATIC_STRINGS);
	g_object_class_install_properties(object_class, N_PROPERTIES, properties);

	/**
	 * DemoCounter::changed:
	 * @self: the counter
	 * @value: the value after the change
	 */
	signals[SIGNAL_CHANGED] = g_signal_new(
		"changed",
		G_TYPE_FROM_CLASS(klass),
		G_SIGNAL_RUN_LAST,
		0,
		NULL, NULL, NULL,
		G_TYPE_NONE,
		1,
		G_TYPE_INT);
}

static void
demo_counter_init(
	DemoCounter *self
){
	self->value = 0;
}

/**
 * demo_counter_new:
 *
 * Returns: (transfer full): a counter whose value is 0
 */
DemoCounter *
demo_counter_new(void)
{
	return (DemoCounter *)g_object_new(DEMO_TYPE_COUNTER, NULL);
}

/**
 * demo_counter_add:
 * @self: the counter
 * @delta: amount to add. Negative values subtract
 *
 * Returns: the value after the addition
 */
gint
demo_counter_add(
	DemoCounter *self,
	gint         delta
){
	g_return_val_if_fail(DEMO_IS_COUNTER(self), 0);

	self->value += delta;
	g_object_notify_by_pspec(G_OBJECT(self), properties[PROP_VALUE]);
	g_signal_emit(self, signals[SIGNAL_CHANGED], 0, self->value);
	return self->value;
}

/**
 * demo_counter_get_value:
 * @self: the counter
 *
 * Returns: the current value
 */
gint
demo_counter_get_value(
	DemoCounter *self
){
	g_return_val_if_fail(DEMO_IS_COUNTER(self), 0);

	return self->value;
}
