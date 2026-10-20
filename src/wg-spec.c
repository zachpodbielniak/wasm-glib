/* wg-spec.c
 *
 * Copyright (C) 2026 Zach Podbielniak
 *
 * SPDX-License-Identifier: AGPL-3.0-or-later
 *
 * Loads wasm-spec.yaml. Unknown keys and wrong node kinds are errors
 * so a typo cannot silently drop a flag. Filesystem checks happen
 * later, in the builder, because a spec can be validated before the
 * sources exist.
 */

#include "wasm-glib.h"

#include <yaml-glib.h>
#include <string.h>

struct _WgSpec {
	GObject parent_instance;
};

typedef struct {
	gchar       *name;
	gchar       *version;
	WgRuntime    runtime;
	gchar       *output_directory;
	gchar       *module;
	gchar      **cflags;
	gchar      **includes;
	gchar      **ldflags;
	gchar      **packages;
	WgToolchain *toolchain;
	GPtrArray   *targets;
} WgSpecPrivate;

G_DEFINE_TYPE_WITH_PRIVATE(WgSpec, wg_spec, G_TYPE_OBJECT)

enum {
	PROP_0,
	PROP_NAME,
	PROP_VERSION,
	PROP_RUNTIME,
	PROP_OUTPUT_DIRECTORY,
	PROP_MODULE,
	PROP_CFLAGS,
	PROP_INCLUDES,
	PROP_LDFLAGS,
	PROP_PACKAGES,
	PROP_TOOLCHAIN,
	N_PROPS
};

static GParamSpec *properties[N_PROPS];

static const gchar *wg_empty_strv[] = { NULL };

static const gchar *spec_keys[] = {
	"name",
	"version",
	"runtime",
	"toolchain",
	"output",
	"cflags",
	"includes",
	"ldflags",
	"packages",
	"targets",
	NULL
};

static const gchar *toolchain_keys[] = {
	"cc",
	"target",
	"sysroot",
	"pkg-config",
	"pkg-config-path",
	"pkg-config-sysroot-dir",
	NULL
};

static const gchar *output_keys[] = {
	"directory",
	"module",
	NULL
};

static const gchar *target_keys[] = {
	"name",
	"kind",
	"sources",
	"includes",
	"cflags",
	"ldflags",
	"packages",
	"libs",
	"exports",
	NULL
};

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

static gboolean
blank(const gchar *text)
{
	return text == NULL || text[0] == '\0';
}

static gboolean
valid_name(
	const gchar *name,
	const gchar *where,
	GError     **error
){
	const gchar *cursor;

	if (blank(name))
	{
		g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
			"%s must be a non-empty string", where);
		return FALSE;
	}

	for (cursor = name; *cursor != '\0'; cursor++)
	{
		if (*cursor == '/' || *cursor == '\\' ||
			g_ascii_isspace(*cursor))
		{
			g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
				"%s '%s' cannot contain whitespace or a slash",
				where, name);
			return FALSE;
		}
	}

	return TRUE;
}

static void
wg_spec_dispose(GObject *object)
{
	WgSpec *self;
	WgSpecPrivate *priv;

	self = WG_SPEC(object);
	priv = wg_spec_get_instance_private(self);

	g_clear_object(&priv->toolchain);
	g_clear_pointer(&priv->targets, g_ptr_array_unref);

	G_OBJECT_CLASS(wg_spec_parent_class)->dispose(object);
}

static void
wg_spec_finalize(GObject *object)
{
	WgSpec *self;
	WgSpecPrivate *priv;

	self = WG_SPEC(object);
	priv = wg_spec_get_instance_private(self);

	g_free(priv->name);
	g_free(priv->version);
	g_free(priv->output_directory);
	g_free(priv->module);
	g_strfreev(priv->cflags);
	g_strfreev(priv->includes);
	g_strfreev(priv->ldflags);
	g_strfreev(priv->packages);

	G_OBJECT_CLASS(wg_spec_parent_class)->finalize(object);
}

static void
wg_spec_get_property(
	GObject    *object,
	guint       prop_id,
	GValue     *value,
	GParamSpec *pspec
){
	WgSpec *self;
	WgSpecPrivate *priv;

	self = WG_SPEC(object);
	priv = wg_spec_get_instance_private(self);

	switch (prop_id)
	{
		case PROP_NAME:
			g_value_set_string(value, priv->name);
			break;
		case PROP_VERSION:
			g_value_set_string(value, priv->version);
			break;
		case PROP_RUNTIME:
			g_value_set_enum(value, (gint)priv->runtime);
			break;
		case PROP_OUTPUT_DIRECTORY:
			g_value_set_string(value, priv->output_directory);
			break;
		case PROP_MODULE:
			g_value_set_string(value, priv->module);
			break;
		case PROP_CFLAGS:
			g_value_set_boxed(value, priv->cflags);
			break;
		case PROP_INCLUDES:
			g_value_set_boxed(value, priv->includes);
			break;
		case PROP_LDFLAGS:
			g_value_set_boxed(value, priv->ldflags);
			break;
		case PROP_PACKAGES:
			g_value_set_boxed(value, priv->packages);
			break;
		case PROP_TOOLCHAIN:
			g_value_set_object(value, priv->toolchain);
			break;
		default:
			G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
			break;
	}
}

static void
wg_spec_set_property(
	GObject      *object,
	guint         prop_id,
	const GValue *value,
	GParamSpec   *pspec
){
	WgSpec *self;
	WgSpecPrivate *priv;
	WgToolchain *toolchain;

	self = WG_SPEC(object);
	priv = wg_spec_get_instance_private(self);

	switch (prop_id)
	{
		case PROP_NAME:
			assign_string(object, pspec, &priv->name, value);
			break;
		case PROP_VERSION:
			assign_string(object, pspec, &priv->version, value);
			break;
		case PROP_RUNTIME:
			if (priv->runtime == (WgRuntime)g_value_get_enum(value))
				break;
			priv->runtime = (WgRuntime)g_value_get_enum(value);
			g_object_notify_by_pspec(object, pspec);
			break;
		case PROP_OUTPUT_DIRECTORY:
			assign_string(object, pspec, &priv->output_directory, value);
			break;
		case PROP_MODULE:
			assign_string(object, pspec, &priv->module, value);
			break;
		case PROP_CFLAGS:
			assign_strv(object, pspec, &priv->cflags, value);
			break;
		case PROP_INCLUDES:
			assign_strv(object, pspec, &priv->includes, value);
			break;
		case PROP_LDFLAGS:
			assign_strv(object, pspec, &priv->ldflags, value);
			break;
		case PROP_PACKAGES:
			assign_strv(object, pspec, &priv->packages, value);
			break;
		case PROP_TOOLCHAIN:
			toolchain = g_value_get_object(value);
			if (toolchain == priv->toolchain)
				break;
			if (toolchain != NULL)
				g_object_ref(toolchain);
			g_clear_object(&priv->toolchain);
			priv->toolchain = toolchain;
			if (priv->toolchain == NULL)
				priv->toolchain = wg_toolchain_new();
			g_object_notify_by_pspec(object, pspec);
			break;
		default:
			G_OBJECT_WARN_INVALID_PROPERTY_ID(object, prop_id, pspec);
			break;
	}
}

static void
wg_spec_class_init(WgSpecClass *klass)
{
	GObjectClass *object_class;
	GParamFlags flags;

	object_class = G_OBJECT_CLASS(klass);
	object_class->dispose = wg_spec_dispose;
	object_class->finalize = wg_spec_finalize;
	object_class->get_property = wg_spec_get_property;
	object_class->set_property = wg_spec_set_property;

	flags = G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS | G_PARAM_EXPLICIT_NOTIFY;

	properties[PROP_NAME] = g_param_spec_string(
		"name", "name",
		"Project name. Used as the module basename when output.module is unset",
		NULL, flags);
	properties[PROP_VERSION] = g_param_spec_string(
		"version", "version",
		"Project version recorded from the spec. Defaults to 0.0.0",
		"0.0.0", flags);
	properties[PROP_RUNTIME] = g_param_spec_enum(
		"runtime", "runtime",
		"wasi or emscripten",
		WG_TYPE_RUNTIME, WG_RUNTIME_WASI, flags);
	properties[PROP_OUTPUT_DIRECTORY] = g_param_spec_string(
		"output-directory", "output-directory",
		"Directory for modules and object files",
		"build/wasm", flags);
	properties[PROP_MODULE] = g_param_spec_string(
		"module", "module",
		"Output filename for a single-target spec. Ignored as a default when unset",
		NULL, flags);
	properties[PROP_CFLAGS] = g_param_spec_boxed(
		"cflags", "cflags",
		"Compiler arguments applied to every target",
		G_TYPE_STRV, flags);
	properties[PROP_INCLUDES] = g_param_spec_boxed(
		"includes", "includes",
		"Include directories applied to every target",
		G_TYPE_STRV, flags);
	properties[PROP_LDFLAGS] = g_param_spec_boxed(
		"ldflags", "ldflags",
		"Linker arguments applied to every target",
		G_TYPE_STRV, flags);
	properties[PROP_PACKAGES] = g_param_spec_boxed(
		"packages", "packages",
		"pkg-config packages applied to every target",
		G_TYPE_STRV, flags);
	properties[PROP_TOOLCHAIN] = g_param_spec_object(
		"toolchain", "toolchain",
		"Compiler and pkg-config overrides",
		WG_TYPE_TOOLCHAIN, flags);

	g_object_class_install_properties(object_class, N_PROPS, properties);
}

static void
wg_spec_init(WgSpec *self)
{
	WgSpecPrivate *priv;

	priv = wg_spec_get_instance_private(self);
	/* Param-spec defaults are not applied unless the property is
	 * CONSTRUCT. These two are part of the spec contract. */
	priv->version = g_strdup("0.0.0");
	priv->output_directory = g_strdup("build/wasm");
	priv->runtime = WG_RUNTIME_WASI;
	priv->toolchain = wg_toolchain_new();
	priv->targets = g_ptr_array_new_with_free_func(g_object_unref);
}

WgSpec *
wg_spec_new(void)
{
	return g_object_new(WG_TYPE_SPEC, NULL);
}

const gchar *
wg_spec_get_name(WgSpec *self)
{
	WgSpecPrivate *priv;

	g_return_val_if_fail(WG_IS_SPEC(self), NULL);
	priv = wg_spec_get_instance_private(self);
	return priv->name;
}

void
wg_spec_set_name(
	WgSpec      *self,
	const gchar *name
){
	g_return_if_fail(WG_IS_SPEC(self));
	g_object_set(self, "name", name, NULL);
}

const gchar *
wg_spec_get_version(WgSpec *self)
{
	WgSpecPrivate *priv;

	g_return_val_if_fail(WG_IS_SPEC(self), NULL);
	priv = wg_spec_get_instance_private(self);
	return priv->version;
}

void
wg_spec_set_version(
	WgSpec      *self,
	const gchar *version
){
	g_return_if_fail(WG_IS_SPEC(self));
	g_object_set(self, "version", version, NULL);
}

WgRuntime
wg_spec_get_runtime(WgSpec *self)
{
	WgSpecPrivate *priv;

	g_return_val_if_fail(WG_IS_SPEC(self), WG_RUNTIME_WASI);
	priv = wg_spec_get_instance_private(self);
	return priv->runtime;
}

void
wg_spec_set_runtime(
	WgSpec    *self,
	WgRuntime  runtime
){
	g_return_if_fail(WG_IS_SPEC(self));
	g_object_set(self, "runtime", runtime, NULL);
}

const gchar *
wg_spec_get_output_directory(WgSpec *self)
{
	WgSpecPrivate *priv;

	g_return_val_if_fail(WG_IS_SPEC(self), NULL);
	priv = wg_spec_get_instance_private(self);
	return priv->output_directory;
}

void
wg_spec_set_output_directory(
	WgSpec      *self,
	const gchar *directory
){
	g_return_if_fail(WG_IS_SPEC(self));
	g_object_set(self, "output-directory", directory, NULL);
}

const gchar *
wg_spec_get_module(WgSpec *self)
{
	WgSpecPrivate *priv;

	g_return_val_if_fail(WG_IS_SPEC(self), NULL);
	priv = wg_spec_get_instance_private(self);
	return priv->module;
}

void
wg_spec_set_module(
	WgSpec      *self,
	const gchar *module
){
	g_return_if_fail(WG_IS_SPEC(self));
	g_object_set(self, "module", module, NULL);
}

const gchar * const *
wg_spec_get_cflags(WgSpec *self)
{
	WgSpecPrivate *priv;

	g_return_val_if_fail(WG_IS_SPEC(self), wg_empty_strv);
	priv = wg_spec_get_instance_private(self);
	return strv_or_empty(priv->cflags);
}

void
wg_spec_set_cflags(
	WgSpec               *self,
	const gchar * const  *cflags
){
	g_return_if_fail(WG_IS_SPEC(self));
	g_object_set(self, "cflags", cflags, NULL);
}

const gchar * const *
wg_spec_get_includes(WgSpec *self)
{
	WgSpecPrivate *priv;

	g_return_val_if_fail(WG_IS_SPEC(self), wg_empty_strv);
	priv = wg_spec_get_instance_private(self);
	return strv_or_empty(priv->includes);
}

void
wg_spec_set_includes(
	WgSpec               *self,
	const gchar * const  *includes
){
	g_return_if_fail(WG_IS_SPEC(self));
	g_object_set(self, "includes", includes, NULL);
}

const gchar * const *
wg_spec_get_ldflags(WgSpec *self)
{
	WgSpecPrivate *priv;

	g_return_val_if_fail(WG_IS_SPEC(self), wg_empty_strv);
	priv = wg_spec_get_instance_private(self);
	return strv_or_empty(priv->ldflags);
}

void
wg_spec_set_ldflags(
	WgSpec               *self,
	const gchar * const  *ldflags
){
	g_return_if_fail(WG_IS_SPEC(self));
	g_object_set(self, "ldflags", ldflags, NULL);
}

const gchar * const *
wg_spec_get_packages(WgSpec *self)
{
	WgSpecPrivate *priv;

	g_return_val_if_fail(WG_IS_SPEC(self), wg_empty_strv);
	priv = wg_spec_get_instance_private(self);
	return strv_or_empty(priv->packages);
}

void
wg_spec_set_packages(
	WgSpec               *self,
	const gchar * const  *packages
){
	g_return_if_fail(WG_IS_SPEC(self));
	g_object_set(self, "packages", packages, NULL);
}

WgToolchain *
wg_spec_get_toolchain(WgSpec *self)
{
	WgSpecPrivate *priv;

	g_return_val_if_fail(WG_IS_SPEC(self), NULL);
	priv = wg_spec_get_instance_private(self);
	return priv->toolchain;
}

void
wg_spec_add_target(
	WgSpec   *self,
	WgTarget *target
){
	WgSpecPrivate *priv;

	g_return_if_fail(WG_IS_SPEC(self));
	g_return_if_fail(WG_IS_TARGET(target));

	priv = wg_spec_get_instance_private(self);
	g_ptr_array_add(priv->targets, g_object_ref(target));
}

guint
wg_spec_get_n_targets(WgSpec *self)
{
	WgSpecPrivate *priv;

	g_return_val_if_fail(WG_IS_SPEC(self), 0);
	priv = wg_spec_get_instance_private(self);
	return priv->targets->len;
}

WgTarget *
wg_spec_get_target(
	WgSpec *self,
	guint   index
){
	WgSpecPrivate *priv;

	g_return_val_if_fail(WG_IS_SPEC(self), NULL);
	priv = wg_spec_get_instance_private(self);

	if (index >= priv->targets->len)
		return NULL;

	return (WgTarget *)g_ptr_array_index(priv->targets, index);
}

gboolean
wg_spec_validate(
	WgSpec  *self,
	GError **error
){
	WgSpecPrivate *priv;
	guint i;

	g_return_val_if_fail(WG_IS_SPEC(self), FALSE);

	priv = wg_spec_get_instance_private(self);

	if (!valid_name(priv->name, "name", error))
		return FALSE;

	if (blank(priv->version))
	{
		g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
			"version must be a non-empty string");
		return FALSE;
	}

	if (blank(priv->output_directory))
	{
		g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
			"output.directory must be a non-empty string");
		return FALSE;
	}

	if (priv->targets->len == 0)
	{
		g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
			"targets must contain at least one target");
		return FALSE;
	}

	if (!blank(priv->module) && priv->targets->len > 1)
	{
		g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
			"output.module is only valid when the spec has one target");
		return FALSE;
	}

	for (i = 0; i < priv->targets->len; i++)
	{
		WgTarget *target;
		const gchar *name;
		const gchar * const *sources;
		guint other;
		g_autofree gchar *where = NULL;

		target = (WgTarget *)g_ptr_array_index(priv->targets, i);
		where = g_strdup_printf("targets[%u].name", i);
		name = wg_target_get_name(target);

		if (!valid_name(name, where, error))
			return FALSE;

		sources = wg_target_get_sources(target);
		if (sources[0] == NULL)
		{
			g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
				"targets[%u].sources must list at least one file",
				i);
			return FALSE;
		}

		for (other = 0; other < i; other++)
		{
			WgTarget *earlier;

			earlier = (WgTarget *)g_ptr_array_index(priv->targets, other);
			if (g_strcmp0(wg_target_get_name(earlier), name) == 0)
			{
				g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
					"duplicate target name '%s'", name);
				return FALSE;
			}
		}
	}

	return TRUE;
}

static gboolean
check_keys(
	YamlMapping          *mapping,
	const gchar * const  *allowed,
	const gchar          *where,
	GError              **error
){
	GList *members;
	GList *link;

	members = yaml_mapping_get_members(mapping);

	for (link = members; link != NULL; link = link->next)
	{
		const gchar *key;
		guint i;
		gboolean found;

		key = (const gchar *)link->data;
		found = FALSE;

		for (i = 0; allowed[i] != NULL; i++)
		{
			if (g_strcmp0(key, allowed[i]) == 0)
			{
				found = TRUE;
				break;
			}
		}

		if (!found)
		{
			g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
				"unknown key '%s' in %s", key, where);
			g_list_free(members);
			return FALSE;
		}
	}

	g_list_free(members);
	return TRUE;
}

static gboolean
take_string(
	YamlMapping  *mapping,
	const gchar  *key,
	const gchar  *where,
	gboolean      required,
	gchar       **out,
	GError      **error
){
	YamlNode *node;
	const gchar *text;

	node = yaml_mapping_get_member(mapping, key);

	if (node == NULL || yaml_node_get_node_type(node) == YAML_NODE_NULL)
	{
		if (!required)
		{
			*out = NULL;
			return TRUE;
		}

		g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
			"%s is required", where);
		return FALSE;
	}

	if (yaml_node_get_node_type(node) != YAML_NODE_SCALAR)
	{
		g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
			"%s must be a string", where);
		return FALSE;
	}

	text = yaml_node_get_scalar(node);
	*out = g_strdup(text != NULL ? text : "");
	return TRUE;
}

static gboolean
take_strv(
	YamlMapping  *mapping,
	const gchar  *key,
	const gchar  *where,
	gchar      ***out,
	GError      **error
){
	YamlNode *node;
	YamlSequence *sequence;
	gchar **values;
	guint length;
	guint i;

	node = yaml_mapping_get_member(mapping, key);

	if (node == NULL || yaml_node_get_node_type(node) == YAML_NODE_NULL)
	{
		*out = NULL;
		return TRUE;
	}

	if (yaml_node_get_node_type(node) != YAML_NODE_SEQUENCE)
	{
		g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
			"%s must be a sequence of strings", where);
		return FALSE;
	}

	sequence = yaml_node_get_sequence(node);
	length = yaml_sequence_get_length(sequence);
	values = g_new0(gchar *, (gsize)length + 1);

	for (i = 0; i < length; i++)
	{
		YamlNode *element;
		const gchar *text;

		element = yaml_sequence_get_element(sequence, i);

		if (element == NULL ||
			yaml_node_get_node_type(element) != YAML_NODE_SCALAR)
		{
			g_strfreev(values);
			g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
				"%s[%u] must be a string", where, i);
			return FALSE;
		}

		text = yaml_node_get_scalar(element);
		values[i] = g_strdup(text != NULL ? text : "");
	}

	*out = values;
	return TRUE;
}

static gboolean
apply_toolchain(
	WgToolchain  *toolchain,
	YamlMapping  *mapping,
	GError      **error
){
	g_autofree gchar *cc = NULL;
	g_autofree gchar *target = NULL;
	g_autofree gchar *sysroot = NULL;
	g_autofree gchar *pkg_config = NULL;
	g_autofree gchar *pkg_config_path = NULL;
	g_autofree gchar *pkg_config_sysroot = NULL;

	if (!check_keys(mapping, toolchain_keys, "toolchain", error))
		return FALSE;
	if (!take_string(mapping, "cc", "toolchain.cc", FALSE, &cc, error))
		return FALSE;
	if (!take_string(mapping, "target", "toolchain.target", FALSE, &target, error))
		return FALSE;
	if (!take_string(mapping, "sysroot", "toolchain.sysroot", FALSE, &sysroot, error))
		return FALSE;
	if (!take_string(mapping, "pkg-config", "toolchain.pkg-config", FALSE, &pkg_config, error))
		return FALSE;
	if (!take_string(mapping, "pkg-config-path", "toolchain.pkg-config-path", FALSE, &pkg_config_path, error))
		return FALSE;
	if (!take_string(mapping, "pkg-config-sysroot-dir", "toolchain.pkg-config-sysroot-dir", FALSE, &pkg_config_sysroot, error))
		return FALSE;

	if (cc != NULL)
		wg_toolchain_set_cc(toolchain, cc);
	if (target != NULL)
		wg_toolchain_set_target(toolchain, target);
	if (sysroot != NULL)
		wg_toolchain_set_sysroot(toolchain, sysroot);
	if (pkg_config != NULL)
		wg_toolchain_set_pkg_config(toolchain, pkg_config);
	if (pkg_config_path != NULL)
		wg_toolchain_set_pkg_config_path(toolchain, pkg_config_path);
	if (pkg_config_sysroot != NULL)
		wg_toolchain_set_pkg_config_sysroot(toolchain, pkg_config_sysroot);

	return TRUE;
}

static WgTarget *
parse_target(
	YamlMapping *mapping,
	guint        index,
	GError     **error
){
	g_autoptr(WgTarget) target = NULL;
	g_autofree gchar *where = NULL;
	g_autofree gchar *name = NULL;
	g_autofree gchar *kind_text = NULL;
	g_auto(GStrv) sources = NULL;
	g_auto(GStrv) includes = NULL;
	g_auto(GStrv) cflags = NULL;
	g_auto(GStrv) ldflags = NULL;
	g_auto(GStrv) packages = NULL;
	g_auto(GStrv) libs = NULL;
	g_auto(GStrv) exports = NULL;
	gint kind;

	where = g_strdup_printf("targets[%u]", index);

	if (!check_keys(mapping, target_keys, where, error))
		return NULL;

	{
		g_autofree gchar *name_where = NULL;
		g_autofree gchar *kind_where = NULL;
		g_autofree gchar *sources_where = NULL;

		name_where = g_strdup_printf("%s.name", where);
		kind_where = g_strdup_printf("%s.kind", where);
		sources_where = g_strdup_printf("%s.sources", where);

		if (!take_string(mapping, "name", name_where, TRUE, &name, error))
			return NULL;
		if (!take_string(mapping, "kind", kind_where, FALSE, &kind_text, error))
			return NULL;
		if (!take_strv(mapping, "sources", sources_where, &sources, error))
			return NULL;
	}

	{
		g_autofree gchar *includes_where = NULL;
		g_autofree gchar *cflags_where = NULL;
		g_autofree gchar *ldflags_where = NULL;
		g_autofree gchar *packages_where = NULL;
		g_autofree gchar *libs_where = NULL;
		g_autofree gchar *exports_where = NULL;

		includes_where = g_strdup_printf("%s.includes", where);
		cflags_where = g_strdup_printf("%s.cflags", where);
		ldflags_where = g_strdup_printf("%s.ldflags", where);
		packages_where = g_strdup_printf("%s.packages", where);
		libs_where = g_strdup_printf("%s.libs", where);
		exports_where = g_strdup_printf("%s.exports", where);

		if (!take_strv(mapping, "includes", includes_where, &includes, error))
			return NULL;
		if (!take_strv(mapping, "cflags", cflags_where, &cflags, error))
			return NULL;
		if (!take_strv(mapping, "ldflags", ldflags_where, &ldflags, error))
			return NULL;
		if (!take_strv(mapping, "packages", packages_where, &packages, error))
			return NULL;
		if (!take_strv(mapping, "libs", libs_where, &libs, error))
			return NULL;
		if (!take_strv(mapping, "exports", exports_where, &exports, error))
			return NULL;
	}

	kind = (gint)WG_TARGET_KIND_EXECUTABLE;
	if (kind_text != NULL &&
		!wg_enum_from_nick(WG_TYPE_TARGET_KIND, kind_text, &kind, error))
	{
		g_prefix_error(error, "%s.kind: ", where);
		return NULL;
	}

	target = wg_target_new();
	wg_target_set_name(target, name);
	wg_target_set_kind(target, (WgTargetKind)kind);
	if (sources != NULL)
		wg_target_set_sources(target, (const gchar * const *)sources);
	if (includes != NULL)
		wg_target_set_includes(target, (const gchar * const *)includes);
	if (cflags != NULL)
		wg_target_set_cflags(target, (const gchar * const *)cflags);
	if (ldflags != NULL)
		wg_target_set_ldflags(target, (const gchar * const *)ldflags);
	if (packages != NULL)
		wg_target_set_packages(target, (const gchar * const *)packages);
	if (libs != NULL)
		wg_target_set_libs(target, (const gchar * const *)libs);
	if (exports != NULL)
		wg_target_set_exports(target, (const gchar * const *)exports);

	return g_steal_pointer(&target);
}

static gboolean
load_root(
	WgSpec    *spec,
	YamlNode  *root,
	GError   **error
){
	YamlMapping *mapping;
	YamlNode *node;
	g_autofree gchar *name = NULL;
	g_autofree gchar *version = NULL;
	g_autofree gchar *runtime_text = NULL;
	g_auto(GStrv) cflags = NULL;
	g_auto(GStrv) includes = NULL;
	g_auto(GStrv) ldflags = NULL;
	g_auto(GStrv) packages = NULL;

	if (root == NULL || yaml_node_get_node_type(root) != YAML_NODE_MAPPING)
	{
		g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
			"wasm spec must be a mapping");
		return FALSE;
	}

	mapping = yaml_node_get_mapping(root);

	if (!check_keys(mapping, spec_keys, "spec", error))
		return FALSE;
	if (!take_string(mapping, "name", "name", TRUE, &name, error))
		return FALSE;
	if (!take_string(mapping, "version", "version", FALSE, &version, error))
		return FALSE;
	if (!take_string(mapping, "runtime", "runtime", FALSE, &runtime_text, error))
		return FALSE;
	if (!take_strv(mapping, "cflags", "cflags", &cflags, error))
		return FALSE;
	if (!take_strv(mapping, "includes", "includes", &includes, error))
		return FALSE;
	if (!take_strv(mapping, "ldflags", "ldflags", &ldflags, error))
		return FALSE;
	if (!take_strv(mapping, "packages", "packages", &packages, error))
		return FALSE;

	wg_spec_set_name(spec, name);
	if (version != NULL)
		wg_spec_set_version(spec, version);

	if (runtime_text != NULL)
	{
		gint runtime;

		if (!wg_enum_from_nick(WG_TYPE_RUNTIME, runtime_text, &runtime, error))
		{
			g_prefix_error(error, "runtime: ");
			return FALSE;
		}
		wg_spec_set_runtime(spec, (WgRuntime)runtime);
	}

	if (cflags != NULL)
		wg_spec_set_cflags(spec, (const gchar * const *)cflags);
	if (includes != NULL)
		wg_spec_set_includes(spec, (const gchar * const *)includes);
	if (ldflags != NULL)
		wg_spec_set_ldflags(spec, (const gchar * const *)ldflags);
	if (packages != NULL)
		wg_spec_set_packages(spec, (const gchar * const *)packages);

	node = yaml_mapping_get_member(mapping, "toolchain");
	if (node != NULL && yaml_node_get_node_type(node) != YAML_NODE_NULL)
	{
		if (yaml_node_get_node_type(node) != YAML_NODE_MAPPING)
		{
			g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
				"toolchain must be a mapping");
			return FALSE;
		}
		if (!apply_toolchain(wg_spec_get_toolchain(spec),
			yaml_node_get_mapping(node), error))
			return FALSE;
	}

	node = yaml_mapping_get_member(mapping, "output");
	if (node != NULL && yaml_node_get_node_type(node) != YAML_NODE_NULL)
	{
		YamlMapping *output;
		g_autofree gchar *directory = NULL;
		g_autofree gchar *module = NULL;

		if (yaml_node_get_node_type(node) != YAML_NODE_MAPPING)
		{
			g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
				"output must be a mapping");
			return FALSE;
		}

		output = yaml_node_get_mapping(node);
		if (!check_keys(output, output_keys, "output", error))
			return FALSE;
		if (!take_string(output, "directory", "output.directory", FALSE, &directory, error))
			return FALSE;
		if (!take_string(output, "module", "output.module", FALSE, &module, error))
			return FALSE;
		if (directory != NULL)
			wg_spec_set_output_directory(spec, directory);
		if (module != NULL)
			wg_spec_set_module(spec, module);
	}

	node = yaml_mapping_get_member(mapping, "targets");
	if (node == NULL || yaml_node_get_node_type(node) == YAML_NODE_NULL)
	{
		g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
			"targets is required");
		return FALSE;
	}
	if (yaml_node_get_node_type(node) != YAML_NODE_SEQUENCE)
	{
		g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
			"targets must be a sequence");
		return FALSE;
	}

	{
		YamlSequence *targets;
		guint length;
		guint i;

		targets = yaml_node_get_sequence(node);
		length = yaml_sequence_get_length(targets);

		for (i = 0; i < length; i++)
		{
			YamlNode *element;
			g_autoptr(WgTarget) target = NULL;

			element = yaml_sequence_get_element(targets, i);
			if (element == NULL ||
				yaml_node_get_node_type(element) != YAML_NODE_MAPPING)
			{
				g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
					"targets[%u] must be a mapping", i);
				return FALSE;
			}

			target = parse_target(yaml_node_get_mapping(element), i, error);
			if (target == NULL)
				return FALSE;

			wg_spec_add_target(spec, target);
		}
	}

	return wg_spec_validate(spec, error);
}

static WgSpec *
finish_load(
	YamlParser *parser,
	gboolean    loaded,
	GError     *parse_error,
	GError    **error
){
	g_autoptr(WgSpec) spec = NULL;
	YamlNode *root;

	if (!loaded)
	{
		g_set_error(error, WG_ERROR, WG_ERROR_SPEC,
			"cannot parse wasm spec: %s",
			parse_error != NULL ? parse_error->message : "unknown error");
		g_clear_error(&parse_error);
		return NULL;
	}

	g_clear_error(&parse_error);
	root = yaml_parser_get_root(parser);
	spec = wg_spec_new();

	if (!load_root(spec, root, error))
		return NULL;

	return g_steal_pointer(&spec);
}

WgSpec *
wg_spec_load_data(
	const gchar  *data,
	gssize        length,
	GError      **error
){
	g_autoptr(YamlParser) parser = NULL;
	GError *parse_error;
	gboolean loaded;

	g_return_val_if_fail(data != NULL, NULL);

	parse_error = NULL;
	parser = yaml_parser_new();
	loaded = yaml_parser_load_from_data(parser, data, length, &parse_error);
	return finish_load(parser, loaded, parse_error, error);
}

WgSpec *
wg_spec_load_file(
	const gchar  *path,
	GError      **error
){
	g_autoptr(YamlParser) parser = NULL;
	GError *parse_error;
	gboolean loaded;

	g_return_val_if_fail(path != NULL, NULL);

	parse_error = NULL;
	parser = yaml_parser_new();
	loaded = yaml_parser_load_from_file(parser, path, &parse_error);
	return finish_load(parser, loaded, parse_error, error);
}
