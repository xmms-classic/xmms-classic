#include "prefs_plugin.h"

#include "libxmms/ctrlproto.h"
#include "i18n.h"

static PrefsClient *plugin_client;
static GPtrArray *plugin_entries[6];
static GList *plugin_views[6];

static guint16 plugin_category(PrefPluginKind kind)
{
	switch (kind)
	{
	case PREF_PLUGIN_INPUT:
		return XMMS_CTRL_PLUGIN_INPUT;
	case PREF_PLUGIN_OUTPUT:
		return XMMS_CTRL_PLUGIN_OUTPUT;
	case PREF_PLUGIN_GENERAL:
		return XMMS_CTRL_PLUGIN_GENERAL;
	case PREF_PLUGIN_VIS:
		return XMMS_CTRL_PLUGIN_VIS;
	case PREF_PLUGIN_EFFECT:
		return XMMS_CTRL_PLUGIN_EFFECT;
	case PREF_PLUGIN_VIS_CLIENT:
		return XMMS_CTRL_PLUGIN_VIS_CLIENT;
	}
	return XMMS_CTRL_PLUGIN_INPUT;
}

static void clear_entries(PrefPluginKind kind)
{
	if (plugin_entries[kind])
		g_ptr_array_unref(plugin_entries[kind]);
	plugin_entries[kind] = NULL;
	g_list_free(plugin_views[kind]);
	plugin_views[kind] = NULL;
}

gboolean prefs_plugin_refresh(PrefPluginKind kind)
{
	GPtrArray *entries;
	gboolean ok = TRUE;
	guint i;

	clear_entries(kind);
	entries = prefs_client_list_plugins(plugin_client,
					    plugin_category(kind));
	if (!entries)
	{
		entries = g_ptr_array_new_with_free_func(
			prefs_plugin_entry_free);
		ok = FALSE;
	}
	plugin_entries[kind] = entries;
	for (i = 0; i < entries->len; i++)
		plugin_views[kind] = g_list_append(plugin_views[kind],
						  g_ptr_array_index(entries, i));
	return ok;
}

gboolean prefs_plugin_init(PrefsClient *client)
{
	PrefPluginKind kind;
	gboolean ok = TRUE;

	plugin_client = client;
	for (kind = PREF_PLUGIN_INPUT; kind <= PREF_PLUGIN_VIS_CLIENT; kind++)
	{
		clear_entries(kind);
		if (!prefs_plugin_refresh(kind))
			ok = FALSE;
	}
	return ok;
}

static GList *plugin_list(PrefPluginKind kind)
{
	if (!plugin_entries[kind])
		prefs_plugin_refresh(kind);
	return plugin_views[kind];
}

static PrefsPluginEntry *plugin_at(PrefPluginKind kind, gint index)
{
	if (!plugin_entries[kind] || index < 0 ||
	    index >= (gint) plugin_entries[kind]->len)
		return NULL;
	return g_ptr_array_index(plugin_entries[kind], index);
}

static gchar *plugin_description(gpointer plugin)
{
	PrefsPluginEntry *entry = plugin;

	return g_strdup(entry && entry->description ? entry->description : "");
}

static gboolean plugin_has_configure(gpointer plugin)
{
	PrefsPluginEntry *entry = plugin;

	return entry && (entry->flags & XMMS_CTRL_PLUGIN_CONFIGURABLE);
}

static gboolean plugin_has_about(gpointer plugin)
{
	PrefsPluginEntry *entry = plugin;

	return entry && (entry->flags & XMMS_CTRL_PLUGIN_ABOUTABLE);
}

static gboolean plugin_enabled(gint index, PrefPluginKind kind)
{
	PrefsPluginEntry *entry = plugin_at(kind, index);

	return entry && (entry->flags & XMMS_CTRL_PLUGIN_ENABLED);
}

static void plugin_set_enabled(gint index, gboolean enabled,
			       PrefPluginKind kind)
{
	PrefsPluginEntry *entry = plugin_at(kind, index);

	if (!entry)
		return;
	if (!prefs_client_set_plugin_enabled(plugin_client,
					     plugin_category(kind),
					     entry->index, enabled))
		return;
	if (enabled)
		entry->flags |= XMMS_CTRL_PLUGIN_ENABLED;
	else
		entry->flags &= ~XMMS_CTRL_PLUGIN_ENABLED;
}

static void plugin_configure(gint index, PrefPluginKind kind)
{
	PrefsPluginEntry *entry = plugin_at(kind, index);

	if (entry)
		prefs_client_plugin_configure(plugin_client,
					      plugin_category(kind),
					      entry->index);
}

static void plugin_about(gint index, PrefPluginKind kind)
{
	PrefsPluginEntry *entry = plugin_at(kind, index);

	if (entry)
		prefs_client_plugin_about(plugin_client,
					  plugin_category(kind),
					  entry->index);
}

static GList *input_list(void)
{
	return plugin_list(PREF_PLUGIN_INPUT);
}

static GList *output_list(void)
{
	return plugin_list(PREF_PLUGIN_OUTPUT);
}

static GList *general_list(void)
{
	return plugin_list(PREF_PLUGIN_GENERAL);
}

static GList *vis_list(void)
{
	return plugin_list(PREF_PLUGIN_VIS);
}

static GList *effect_list(void)
{
	return plugin_list(PREF_PLUGIN_EFFECT);
}

static GList *vis_client_list(void)
{
	return plugin_list(PREF_PLUGIN_VIS_CLIENT);
}

static void vis_reload(void)
{
	prefs_plugin_refresh(PREF_PLUGIN_VIS);
}

static void vis_client_reload(void)
{
	prefs_plugin_refresh(PREF_PLUGIN_VIS_CLIENT);
}

static void input_reload(void)
{
	prefs_plugin_refresh(PREF_PLUGIN_INPUT);
}

static void general_reload(void)
{
	prefs_plugin_refresh(PREF_PLUGIN_GENERAL);
}

static void effect_reload(void)
{
	prefs_plugin_refresh(PREF_PLUGIN_EFFECT);
}

static gboolean input_enabled(gint index)
{
	return plugin_enabled(index, PREF_PLUGIN_INPUT);
}

static void input_set_enabled(gint index, gboolean enabled)
{
	plugin_set_enabled(index, enabled, PREF_PLUGIN_INPUT);
}

static void input_configure(gint index)
{
	plugin_configure(index, PREF_PLUGIN_INPUT);
}

static void input_about(gint index)
{
	plugin_about(index, PREF_PLUGIN_INPUT);
}

static gboolean general_enabled(gint index)
{
	return plugin_enabled(index, PREF_PLUGIN_GENERAL);
}

static void general_set_enabled(gint index, gboolean enabled)
{
	plugin_set_enabled(index, enabled, PREF_PLUGIN_GENERAL);
}

static void general_configure(gint index)
{
	plugin_configure(index, PREF_PLUGIN_GENERAL);
}

static void general_about(gint index)
{
	plugin_about(index, PREF_PLUGIN_GENERAL);
}

static gboolean vis_enabled(gint index)
{
	return plugin_enabled(index, PREF_PLUGIN_VIS);
}

static void vis_set_enabled(gint index, gboolean enabled)
{
	plugin_set_enabled(index, enabled, PREF_PLUGIN_VIS);
}

static void vis_configure(gint index)
{
	plugin_configure(index, PREF_PLUGIN_VIS);
}

static void vis_about(gint index)
{
	plugin_about(index, PREF_PLUGIN_VIS);
}

static gboolean effect_enabled(gint index)
{
	return plugin_enabled(index, PREF_PLUGIN_EFFECT);
}

static void effect_set_enabled(gint index, gboolean enabled)
{
	plugin_set_enabled(index, enabled, PREF_PLUGIN_EFFECT);
}

static void effect_configure(gint index)
{
	plugin_configure(index, PREF_PLUGIN_EFFECT);
}

static void effect_about(gint index)
{
	plugin_about(index, PREF_PLUGIN_EFFECT);
}

static gboolean vis_client_enabled(gint index)
{
	return plugin_enabled(index, PREF_PLUGIN_VIS_CLIENT);
}

static void vis_client_set_enabled(gint index, gboolean enabled)
{
	plugin_set_enabled(index, enabled, PREF_PLUGIN_VIS_CLIENT);
}

static void vis_client_configure(gint index)
{
	plugin_configure(index, PREF_PLUGIN_VIS_CLIENT);
}

static void vis_client_about(gint index)
{
	plugin_about(index, PREF_PLUGIN_VIS_CLIENT);
}

static void output_configure(gint index)
{
	plugin_configure(index, PREF_PLUGIN_OUTPUT);
}

static void output_about(gint index)
{
	plugin_about(index, PREF_PLUGIN_OUTPUT);
}

static gint output_current(void)
{
	PrefsPluginEntry *entry;
	guint i;

	if (!plugin_entries[PREF_PLUGIN_OUTPUT])
		prefs_plugin_refresh(PREF_PLUGIN_OUTPUT);
	for (i = 0; i < plugin_entries[PREF_PLUGIN_OUTPUT]->len; i++)
	{
		entry = g_ptr_array_index(plugin_entries[PREF_PLUGIN_OUTPUT], i);
		if (entry->flags & XMMS_CTRL_PLUGIN_SELECTED)
			return i;
	}
	return -1;
}

static gboolean output_commit(gint index)
{
	PrefsPluginEntry *entry = plugin_at(PREF_PLUGIN_OUTPUT, index);
	PrefsPluginEntry *other;
	guint i;

	if (!entry)
		return FALSE;
	if (!prefs_client_select_output(plugin_client, entry->index))
		return FALSE;
	for (i = 0; i < plugin_entries[PREF_PLUGIN_OUTPUT]->len; i++)
	{
		other = g_ptr_array_index(plugin_entries[PREF_PLUGIN_OUTPUT], i);
		other->flags &= ~XMMS_CTRL_PLUGIN_SELECTED;
	}
	entry->flags |= XMMS_CTRL_PLUGIN_SELECTED;
	return TRUE;
}

static const PrefPluginOps input_ops = {
	.frame_title = N_("Input Plugins"),
	.list_spacing = 5,
	.list_height = 160,
	.container = PREF_CONTAINER_LIST,
	.marker = PREF_MARK_DISABLED,
	.has_enable = TRUE,
	.list = input_list,
	.reload = input_reload,
	.description = plugin_description,
	.has_configure = plugin_has_configure,
	.has_about = plugin_has_about,
	.enabled = input_enabled,
	.set_enabled = input_set_enabled,
	.configure = input_configure,
	.about = input_about,
};

static const PrefPluginOps output_ops = {
	.frame_title = N_("Output Plugin"),
	.list_spacing = 10,
	.container = PREF_CONTAINER_DROPDOWN,
	.marker = PREF_MARK_NONE,
	.deferred_commit = TRUE,
	.list = output_list,
	.description = plugin_description,
	.has_configure = plugin_has_configure,
	.has_about = plugin_has_about,
	.configure = output_configure,
	.about = output_about,
	.current = output_current,
	.commit = output_commit,
};

static const PrefPluginOps general_ops = {
	.frame_title = N_("General Plugins"),
	.list_spacing = 10,
	.list_height = 160,
	.container = PREF_CONTAINER_LIST,
	.marker = PREF_MARK_ENABLED,
	.has_enable = TRUE,
	.list = general_list,
	.reload = general_reload,
	.description = plugin_description,
	.has_configure = plugin_has_configure,
	.has_about = plugin_has_about,
	.enabled = general_enabled,
	.set_enabled = general_set_enabled,
	.configure = general_configure,
	.about = general_about,
};

static const PrefPluginOps vis_ops = {
	.frame_title = N_("Visualization Plugins"),
	.list_spacing = 10,
	.list_height = 150,
	.container = PREF_CONTAINER_LIST,
	.marker = PREF_MARK_ENABLED,
	.has_enable = TRUE,
	.external_actions = TRUE,
	.list = vis_list,
	.reload = vis_reload,
	.description = plugin_description,
	.has_configure = plugin_has_configure,
	.has_about = plugin_has_about,
	.enabled = vis_enabled,
	.set_enabled = vis_set_enabled,
	.configure = vis_configure,
	.about = vis_about,
};

static const PrefPluginOps vis_client_ops = {
	.frame_title = N_("Wayland visualization plugins"),
	.list_spacing = 10,
	.list_height = 150,
	.container = PREF_CONTAINER_LIST,
	.marker = PREF_MARK_NONE,
	.has_enable = TRUE,
	.external_actions = TRUE,
	.list = vis_client_list,
	.reload = vis_client_reload,
	.description = plugin_description,
	.has_configure = plugin_has_configure,
	.has_about = plugin_has_about,
	.enabled = vis_client_enabled,
	.set_enabled = vis_client_set_enabled,
	.configure = vis_client_configure,
	.about = vis_client_about,
};

static const PrefPluginOps effect_ops = {
	.frame_title = N_("Effects Plugins"),
	.list_spacing = 10,
	.list_height = 160,
	.container = PREF_CONTAINER_LIST,
	.marker = PREF_MARK_ENABLED,
	.has_enable = TRUE,
	.list = effect_list,
	.reload = effect_reload,
	.description = plugin_description,
	.has_configure = plugin_has_configure,
	.has_about = plugin_has_about,
	.enabled = effect_enabled,
	.set_enabled = effect_set_enabled,
	.configure = effect_configure,
	.about = effect_about,
};

const PrefPluginOps *prefs_plugin_ops(PrefPluginKind kind)
{
	switch (kind)
	{
	case PREF_PLUGIN_INPUT:
		return &input_ops;
	case PREF_PLUGIN_OUTPUT:
		return &output_ops;
	case PREF_PLUGIN_GENERAL:
		return &general_ops;
	case PREF_PLUGIN_VIS:
		return &vis_ops;
	case PREF_PLUGIN_EFFECT:
		return &effect_ops;
	case PREF_PLUGIN_VIS_CLIENT:
		return &vis_client_ops;
	}
	return NULL;
}
