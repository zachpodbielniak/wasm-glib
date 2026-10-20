/* wg-target.c
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * A target is one WebAssembly module. Flags stored here are literal
 * argv elements (`-O2`), not a shell string.
 */

#include "wasm-glib.h"

struct _WgTarget {
	GObject parent_instance;
};

typedef struct {
	gchar        *name;
	WgTargetKind  kind;
	gchar       **sources;
	gchar       **includes;
	gchar       **cflags;
	gchar       **ldflags;
	gchar       **packages;
	gchar       **libs;
	gchar       **exports;
} WgTargetPrivate;

G_DEFINE_TYPE_WITH_PRIVATE(WgTarget, wg_target, G_TYPE_OBJECT)

enum {
	PROP_0,
	PROP_NAME,
	PROP_KIND,
	PROP_SOURCES,
	PROP_INCLUDES,
	PROP_CFLAGS,
	PROP_LDFLAGS,
	PROP_PACKAGES,
	PROP_LIBS,
	PROP_EXPORTS,
	N_PROPS
};

static GParamSpec *properties[N_PROPS];

static const gchar *wg_empty_strv[] = { NULL };

static void
assign_string(
	GObject      *object,
	GParamSpec   *pspec,
	gchar       **slot,
	const GValue *value
){
	const gchar *next;

	next = g_value_get_string(value);
	if (g_strcmp0(*slot, next) == 0)
		return;

	g_free(*slot);
	*slot = g_strdup(next);
	g_object_notify_by_pspec(object, pspec);
}

static void
assign_strv(
	GObject      *object,
	GParamSpec   *pspec,
	gchar      ***slot,
	const GValue *value
){
	const gchar * const *boxed;
	gchar **next;

	boxed = (const gchar * const *)g_value_get_boxed(value);
	if (boxed == NULL && *slot == NULL)
		return;
	if (boxed != NULL && *slot != NULL &&
		g_strv_equal(boxed, (const gchar * const *)*slot))
		return;

	next = boxed == NULL ? NULL : g_strdupv((gchar **)boxed);
	g_strfreev(*slot);
	*slot = next;
	g_object_notify_by_pspec(object, pspec);
}

static const gchar * const *
strv_or_empty(gchar **slot)
{
	if (slot == NULL)
		return wg_empty_strv;
	return (const gchar * const *)slot;
}

static void
wg_target_finalize(GObject *object)
{
	WgTarget *self;
	WgTargetPrivate *priv;

	self = WG_TARGET(object);
	priv = wg_target_get_instance_private(self);

	g_free(priv->name);
	g_strfreev(priv->sources);
	g_strfreev(priv->includes);
	g_strfreev(priv->cflags);
	g_strfreev(priv->ldflags);
	g_strfreev(priv->packages);
	g_strfreev(priv->libs);
	g_strfreev(priv->exports);

	G_OBJECT_CLASS(wg_target_parent_class)->finalize(object);
}

static void
wg_target_get_property(
	GObject    *object,
	guint       prop_id,
	GValue     *value,
	GParamSpec *pspec
){
	WgTarget *self;
	WgTargetPrivate *priv;

	self = WG_TARGET(object);
	priv = wg_target_get_instance_private(self);

	switch (prop_id)
	{
		case PROP_NAME:
			g_value_set_string(value, priv->name);
			break;
		case PROP_KIND:
			g_value_set_enum(value, (gint)priv->kind);
			break;
		case PROP_SOURCES:
			g_value_set_boxed(value, priv->sources);
			break;
		case PROP_INCLUDES:
			g_value_set_boxed(value, priv->includes);
			break;
		case PROP_CFLAGS:
			g_value_set_boxed(value, priv->cflags);
			break;
		case PROP_LDFLAGS:
			g_value_set_boxed(value, priv->ldflags);
			break;
		case PROP_PACKAGES:
			g_value_set_boxed(value, priv->packages);
			break;
		case PROP_LIBS:
			g_value_set_boxed(value, priv->libs);
			break;
		case PROP_EXPORTS:
			g_value_set_boxed(value, priv->exports);
			break;
		default:
			G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
			break;
	}
}

static void
wg_target_set_property(
	GObject      *object,
	guint         prop_id,
	const GValue *value,
	GParamSpec   *pspec
){
	WgTarget *self;
	WgTargetPrivate *priv;

	self = WG_TARGET(object);
	priv = wg_target_get_instance_private(self);

	switch (prop_id)
	{
		case PROP_NAME:
			assign_string(object, pspec, &priv->name, value);
			break;
		case PROP_KIND:
			if (priv->kind == (WgTargetKind)g_value_get_enum(value))
				break;
			priv->kind = (WgTargetKind)g_value_get_enum(value);
			g_object_notify_by_pspec(object, pspec);
			break;
		case PROP_SOURCES:
			assign_strv(object, pspec, &priv->sources, value);
			break;
		case PROP_INCLUDES:
			assign_strv(object, pspec, &priv->includes, value);
			break;
		case PROP_CFLAGS:
			assign_strv(object, pspec, &priv->cflags, value);
			break;
		case PROP_LDFLAGS:
			assign_strv(object, pspec, &priv->ldflags, value);
			break;
		case PROP_PACKAGES:
			assign_strv(object, pspec, &priv->packages, value);
			break;
		case PROP_LIBS:
			assign_strv(object, pspec, &priv->libs, value);
			break;
		case PROP_EXPORTS:
			assign_strv(object, pspec, &priv->exports, value);
			break;
		default:
			G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
			break;
	}
}

static void
wg_target_class_init(WgTargetClass *klass)
{
	GObjectClass *object_class;
	GParamFlags flags;

	object_class = G_OBJECT_CLASS(klass);
	object_class->finalize = wg_target_finalize;
	object_class->get_property = wg_target_get_property;
	object_class->set_property = wg_target_set_property;

	flags = G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS | G_PARAM_EXPLICIT_NOTIFY;

	properties[PROP_NAME] = g_param_spec_string(
		"name", "name",
		"Target name, used as the module basename when a spec has several targets",
		NULL, flags);
	properties[PROP_KIND] = g_param_spec_enum(
		"kind", "kind",
		"executable produces a command module; library produces a reactor",
		WG_TYPE_TARGET_KIND, WG_TARGET_KIND_EXECUTABLE, flags);
	properties[PROP_SOURCES] = g_param_spec_boxed(
		"sources", "sources",
		"C source paths, relative to the spec directory or absolute",
		G_TYPE_STRV, flags);
	properties[PROP_INCLUDES] = g_param_spec_boxed(
		"includes", "includes",
		"Include directories, passed as -I",
		G_TYPE_STRV, flags);
	properties[PROP_CFLAGS] = g_param_spec_boxed(
		"cflags", "cflags",
		"Extra compiler arguments, one argv element each",
		G_TYPE_STRV, flags);
	properties[PROP_LDFLAGS] = g_param_spec_boxed(
		"ldflags", "ldflags",
		"Extra linker arguments, one argv element each",
		G_TYPE_STRV, flags);
	properties[PROP_PACKAGES] = g_param_spec_boxed(
		"packages", "packages",
		"pkg-config packages resolved for the target sysroot",
		G_TYPE_STRV, flags);
	properties[PROP_LIBS] = g_param_spec_boxed(
		"libs", "libs",
		"Libraries. A name becomes -lname; a token starting with - is passed through",
		G_TYPE_STRV, flags);
	properties[PROP_EXPORTS] = g_param_spec_boxed(
		"exports", "exports",
		"Symbols to export. Emscripten prefixes '_' when it is missing",
		G_TYPE_STRV, flags);

	g_object_class_install_properties(object_class, N_PROPS, properties);
}

static void
wg_target_init(WgTarget *self)
{
	WgTargetPrivate *priv;

	priv = wg_target_get_instance_private(self);
	priv->kind = WG_TARGET_KIND_EXECUTABLE;
}

WgTarget *
wg_target_new(void)
{
	return g_object_new(WG_TYPE_TARGET, NULL);
}

const gchar *
wg_target_get_name(WgTarget *self)
{
	WgTargetPrivate *priv;

	g_return_val_if_fail(WG_IS_TARGET(self), NULL);
	priv = wg_target_get_instance_private(self);
	return priv->name;
}

void
wg_target_set_name(
	WgTarget    *self,
	const gchar *name
){
	g_return_if_fail(WG_IS_TARGET(self));
	g_object_set(self, "name", name, NULL);
}

WgTargetKind
wg_target_get_kind(WgTarget *self)
{
	WgTargetPrivate *priv;

	g_return_val_if_fail(WG_IS_TARGET(self), WG_TARGET_KIND_EXECUTABLE);
	priv = wg_target_get_instance_private(self);
	return priv->kind;
}

void
wg_target_set_kind(
	WgTarget     *self,
	WgTargetKind  kind
){
	g_return_if_fail(WG_IS_TARGET(self));
	g_object_set(self, "kind", kind, NULL);
}

const gchar * const *
wg_target_get_sources(WgTarget *self)
{
	WgTargetPrivate *priv;

	g_return_val_if_fail(WG_IS_TARGET(self), wg_empty_strv);
	priv = wg_target_get_instance_private(self);
	return strv_or_empty(priv->sources);
}

void
wg_target_set_sources(
	WgTarget             *self,
	const gchar * const  *sources
){
	g_return_if_fail(WG_IS_TARGET(self));
	g_object_set(self, "sources", sources, NULL);
}

const gchar * const *
wg_target_get_includes(WgTarget *self)
{
	WgTargetPrivate *priv;

	g_return_val_if_fail(WG_IS_TARGET(self), wg_empty_strv);
	priv = wg_target_get_instance_private(self);
	return strv_or_empty(priv->includes);
}

void
wg_target_set_includes(
	WgTarget             *self,
	const gchar * const  *includes
){
	g_return_if_fail(WG_IS_TARGET(self));
	g_object_set(self, "includes", includes, NULL);
}

const gchar * const *
wg_target_get_cflags(WgTarget *self)
{
	WgTargetPrivate *priv;

	g_return_val_if_fail(WG_IS_TARGET(self), wg_empty_strv);
	priv = wg_target_get_instance_private(self);
	return strv_or_empty(priv->cflags);
}

void
wg_target_set_cflags(
	WgTarget             *self,
	const gchar * const  *cflags
){
	g_return_if_fail(WG_IS_TARGET(self));
	g_object_set(self, "cflags", cflags, NULL);
}

const gchar * const *
wg_target_get_ldflags(WgTarget *self)
{
	WgTargetPrivate *priv;

	g_return_val_if_fail(WG_IS_TARGET(self), wg_empty_strv);
	priv = wg_target_get_instance_private(self);
	return strv_or_empty(priv->ldflags);
}

void
wg_target_set_ldflags(
	WgTarget             *self,
	const gchar * const  *ldflags
){
	g_return_if_fail(WG_IS_TARGET(self));
	g_object_set(self, "ldflags", ldflags, NULL);
}

const gchar * const *
wg_target_get_packages(WgTarget *self)
{
	WgTargetPrivate *priv;

	g_return_val_if_fail(WG_IS_TARGET(self), wg_empty_strv);
	priv = wg_target_get_instance_private(self);
	return strv_or_empty(priv->packages);
}

void
wg_target_set_packages(
	WgTarget             *self,
	const gchar * const  *packages
){
	g_return_if_fail(WG_IS_TARGET(self));
	g_object_set(self, "packages", packages, NULL);
}

const gchar * const *
wg_target_get_libs(WgTarget *self)
{
	WgTargetPrivate *priv;

	g_return_val_if_fail(WG_IS_TARGET(self), wg_empty_strv);
	priv = wg_target_get_instance_private(self);
	return strv_or_empty(priv->libs);
}

void
wg_target_set_libs(
	WgTarget             *self,
	const gchar * const  *libs
){
	g_return_if_fail(WG_IS_TARGET(self));
	g_object_set(self, "libs", libs, NULL);
}

const gchar * const *
wg_target_get_exports(WgTarget *self)
{
	WgTargetPrivate *priv;

	g_return_val_if_fail(WG_IS_TARGET(self), wg_empty_strv);
	priv = wg_target_get_instance_private(self);
	return strv_or_empty(priv->exports);
}

void
wg_target_set_exports(
	WgTarget             *self,
	const gchar * const  *exports
){
	g_return_if_fail(WG_IS_TARGET(self));
	g_object_set(self, "exports", exports, NULL);
}
