/* wg-toolchain.c
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Overrides for the compiler. A NULL field means the builder picks
 * the runtime default (clang / wasm32-wasi, or emcc).
 */

#include "wasm-glib.h"

struct _WgToolchain {
	GObject parent_instance;
};

typedef struct {
	gchar *cc;
	gchar *target;
	gchar *sysroot;
	gchar *pkg_config;
	gchar *pkg_config_path;
	gchar *pkg_config_sysroot;
} WgToolchainPrivate;

G_DEFINE_TYPE_WITH_PRIVATE(WgToolchain, wg_toolchain, G_TYPE_OBJECT)

enum {
	PROP_0,
	PROP_CC,
	PROP_TARGET,
	PROP_SYSROOT,
	PROP_PKG_CONFIG,
	PROP_PKG_CONFIG_PATH,
	PROP_PKG_CONFIG_SYSROOT,
	N_PROPS
};

static GParamSpec *properties[N_PROPS];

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
wg_toolchain_finalize(GObject *object)
{
	WgToolchain *self;
	WgToolchainPrivate *priv;

	self = WG_TOOLCHAIN(object);
	priv = wg_toolchain_get_instance_private(self);

	g_free(priv->cc);
	g_free(priv->target);
	g_free(priv->sysroot);
	g_free(priv->pkg_config);
	g_free(priv->pkg_config_path);
	g_free(priv->pkg_config_sysroot);

	G_OBJECT_CLASS(wg_toolchain_parent_class)->finalize(object);
}

static void
wg_toolchain_get_property(
	GObject    *object,
	guint       prop_id,
	GValue     *value,
	GParamSpec *pspec
){
	WgToolchain *self;
	WgToolchainPrivate *priv;

	self = WG_TOOLCHAIN(object);
	priv = wg_toolchain_get_instance_private(self);

	switch (prop_id)
	{
		case PROP_CC:
			g_value_set_string(value, priv->cc);
			break;
		case PROP_TARGET:
			g_value_set_string(value, priv->target);
			break;
		case PROP_SYSROOT:
			g_value_set_string(value, priv->sysroot);
			break;
		case PROP_PKG_CONFIG:
			g_value_set_string(value, priv->pkg_config);
			break;
		case PROP_PKG_CONFIG_PATH:
			g_value_set_string(value, priv->pkg_config_path);
			break;
		case PROP_PKG_CONFIG_SYSROOT:
			g_value_set_string(value, priv->pkg_config_sysroot);
			break;
		default:
			G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
			break;
	}
}

static void
wg_toolchain_set_property(
	GObject      *object,
	guint         prop_id,
	const GValue *value,
	GParamSpec   *pspec
){
	WgToolchain *self;
	WgToolchainPrivate *priv;

	self = WG_TOOLCHAIN(object);
	priv = wg_toolchain_get_instance_private(self);

	switch (prop_id)
	{
		case PROP_CC:
			assign_string(object, pspec, &priv->cc, value);
			break;
		case PROP_TARGET:
			assign_string(object, pspec, &priv->target, value);
			break;
		case PROP_SYSROOT:
			assign_string(object, pspec, &priv->sysroot, value);
			break;
		case PROP_PKG_CONFIG:
			assign_string(object, pspec, &priv->pkg_config, value);
			break;
		case PROP_PKG_CONFIG_PATH:
			assign_string(object, pspec, &priv->pkg_config_path, value);
			break;
		case PROP_PKG_CONFIG_SYSROOT:
			assign_string(object, pspec, &priv->pkg_config_sysroot, value);
			break;
		default:
			G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
			break;
	}
}

static void
wg_toolchain_class_init(WgToolchainClass *klass)
{
	GObjectClass *object_class;
	GParamFlags flags;

	object_class = G_OBJECT_CLASS(klass);
	object_class->finalize = wg_toolchain_finalize;
	object_class->get_property = wg_toolchain_get_property;
	object_class->set_property = wg_toolchain_set_property;

	flags = G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS | G_PARAM_EXPLICIT_NOTIFY;

	properties[PROP_CC] = g_param_spec_string(
		"cc", "cc",
		"Compiler executable. NULL selects clang or emcc from the runtime",
		NULL, flags);
	properties[PROP_TARGET] = g_param_spec_string(
		"target", "target",
		"Compiler triple. NULL selects wasm32-wasi for the wasi runtime",
		NULL, flags);
	properties[PROP_SYSROOT] = g_param_spec_string(
		"sysroot", "sysroot",
		"Passed as --sysroot when set. Fedora's WASI sysroot is /usr/wasm32-wasi",
		NULL, flags);
	properties[PROP_PKG_CONFIG] = g_param_spec_string(
		"pkg-config", "pkg-config",
		"pkg-config executable used to resolve packages",
		NULL, flags);
	properties[PROP_PKG_CONFIG_PATH] = g_param_spec_string(
		"pkg-config-path", "pkg-config-path",
		"PKG_CONFIG_PATH for the target sysroot",
		NULL, flags);
	properties[PROP_PKG_CONFIG_SYSROOT] = g_param_spec_string(
		"pkg-config-sysroot-dir", "pkg-config-sysroot-dir",
		"PKG_CONFIG_SYSROOT_DIR. Relative paths are resolved from the spec directory",
		NULL, flags);

	g_object_class_install_properties(object_class, N_PROPS, properties);
}

static void
wg_toolchain_init(WgToolchain *self)
{
	(void)self;
}

WgToolchain *
wg_toolchain_new(void)
{
	return g_object_new(WG_TYPE_TOOLCHAIN, NULL);
}

const gchar *
wg_toolchain_get_cc(WgToolchain *self)
{
	WgToolchainPrivate *priv;

	g_return_val_if_fail(WG_IS_TOOLCHAIN(self), NULL);
	priv = wg_toolchain_get_instance_private(self);
	return priv->cc;
}

void
wg_toolchain_set_cc(
	WgToolchain *self,
	const gchar *cc
){
	g_return_if_fail(WG_IS_TOOLCHAIN(self));
	g_object_set(self, "cc", cc, NULL);
}

const gchar *
wg_toolchain_get_target(WgToolchain *self)
{
	WgToolchainPrivate *priv;

	g_return_val_if_fail(WG_IS_TOOLCHAIN(self), NULL);
	priv = wg_toolchain_get_instance_private(self);
	return priv->target;
}

void
wg_toolchain_set_target(
	WgToolchain *self,
	const gchar *target
){
	g_return_if_fail(WG_IS_TOOLCHAIN(self));
	g_object_set(self, "target", target, NULL);
}

const gchar *
wg_toolchain_get_sysroot(WgToolchain *self)
{
	WgToolchainPrivate *priv;

	g_return_val_if_fail(WG_IS_TOOLCHAIN(self), NULL);
	priv = wg_toolchain_get_instance_private(self);
	return priv->sysroot;
}

void
wg_toolchain_set_sysroot(
	WgToolchain *self,
	const gchar *sysroot
){
	g_return_if_fail(WG_IS_TOOLCHAIN(self));
	g_object_set(self, "sysroot", sysroot, NULL);
}

const gchar *
wg_toolchain_get_pkg_config(WgToolchain *self)
{
	WgToolchainPrivate *priv;

	g_return_val_if_fail(WG_IS_TOOLCHAIN(self), NULL);
	priv = wg_toolchain_get_instance_private(self);
	return priv->pkg_config;
}

void
wg_toolchain_set_pkg_config(
	WgToolchain *self,
	const gchar *pkg_config
){
	g_return_if_fail(WG_IS_TOOLCHAIN(self));
	g_object_set(self, "pkg-config", pkg_config, NULL);
}

const gchar *
wg_toolchain_get_pkg_config_path(WgToolchain *self)
{
	WgToolchainPrivate *priv;

	g_return_val_if_fail(WG_IS_TOOLCHAIN(self), NULL);
	priv = wg_toolchain_get_instance_private(self);
	return priv->pkg_config_path;
}

void
wg_toolchain_set_pkg_config_path(
	WgToolchain *self,
	const gchar *pkg_config_path
){
	g_return_if_fail(WG_IS_TOOLCHAIN(self));
	g_object_set(self, "pkg-config-path", pkg_config_path, NULL);
}

const gchar *
wg_toolchain_get_pkg_config_sysroot(WgToolchain *self)
{
	WgToolchainPrivate *priv;

	g_return_val_if_fail(WG_IS_TOOLCHAIN(self), NULL);
	priv = wg_toolchain_get_instance_private(self);
	return priv->pkg_config_sysroot;
}

void
wg_toolchain_set_pkg_config_sysroot(
	WgToolchain *self,
	const gchar *pkg_config_sysroot
){
	g_return_if_fail(WG_IS_TOOLCHAIN(self));
	g_object_set(self, "pkg-config-sysroot-dir", pkg_config_sysroot, NULL);
}
