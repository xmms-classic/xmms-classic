#include "prefs_plugin_private.h"

#include "libxmms/ctrlproto.h"
#include "libxmms/util.h"
#include "i18n.h"

PrefsClient *plugin_client;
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

void prefs_plugin_store_entries(PrefPluginKind kind, GPtrArray *entries)
{
	guint i;

	clear_entries(kind);
	plugin_entries[kind] = entries;
	for (i = 0; i < entries->len; i++)
		plugin_views[kind] = g_list_append(plugin_views[kind],
						  g_ptr_array_index(entries, i));
}

typedef struct
{
	PrefPluginKind kind;
	PrefPluginAsyncDone done;
	gpointer data;
} ReloadContext;

static void reload_ready(PrefsClient *client, GPtrArray *plugins,
			 const GError *error, gpointer data)
{
	ReloadContext *context = data;
	const gchar *message = error ? error->message : NULL;
	(void) client;

	if (!error)
		prefs_plugin_store_entries(context->kind, g_ptr_array_ref(plugins));
	context->done(error == NULL, message, context->data);
	g_free(context);
}

void prefs_plugin_reload_async(PrefPluginKind kind, PrefPluginAsyncDone done,
				gpointer data, GCancellable *cancel)
{
	ReloadContext *context = g_new0 (ReloadContext, 1);

	context->kind = kind;
	context->done = done;
	context->data = data;
	prefs_client_list_plugins_async(plugin_client, plugin_category(kind),
					cancel, reload_ready, context);
}

typedef struct
{
	PrefPluginKind kind;
	PrefPluginAsyncDone done;
	gpointer data;
	gboolean update_entry;
	gint index;
	gboolean enabled;
} ActionContext;

guint prefs_plugin_count(PrefPluginKind kind)
{
	return plugin_entries[kind] ? plugin_entries[kind]->len : 0;
}

PrefsPluginEntry *prefs_plugin_at(PrefPluginKind kind, gint index)
{
	if (!plugin_entries[kind] || index < 0 ||
	    index >= (gint) plugin_entries[kind]->len)
		return NULL;
	return g_ptr_array_index(plugin_entries[kind], index);
}

static void action_ready(PrefsClient *client, const GError *error,
			 gpointer data)
{
	ActionContext *context = data;
	const gchar *message = error ? error->message : NULL;
	PrefsPluginEntry *entry;
	(void) client;

	if (!error && context->update_entry)
	{
		entry = prefs_plugin_at(context->kind, context->index);
		if (entry)
		{
			if (context->enabled)
				entry->flags |= XMMS_CTRL_PLUGIN_ENABLED;
			else
				entry->flags &= ~XMMS_CTRL_PLUGIN_ENABLED;
		}
	}
	context->done(error == NULL, message, context->data);
	g_free(context);
}

void prefs_plugin_set_enabled_async(gint index, gboolean enabled,
				     PrefPluginAsyncDone done, gpointer data,
				     GCancellable *cancel,
				     PrefPluginKind kind)
{
	PrefsPluginEntry *entry = prefs_plugin_at(kind, index);
	ActionContext *context;

	if (!entry)
	{
		done(FALSE, _("Unable to find the plugin."), data);
		return;
	}
	context = g_new0 (ActionContext, 1);
	context->kind = kind;
	context->done = done;
	context->data = data;
	context->update_entry = TRUE;
	context->index = index;
	context->enabled = enabled;
	if (entry->identity && entry->identity[0])
		prefs_client_set_plugin_enabled_by_identity_async(
			plugin_client, plugin_category(kind), entry->identity,
			enabled, cancel, action_ready, context);
	else
		prefs_client_set_plugin_enabled_async(plugin_client,
						      plugin_category(kind),
						      entry->index, enabled,
						      cancel, action_ready, context);
}

void prefs_plugin_configure_async(gint index, PrefPluginAsyncDone done,
				   gpointer data, GCancellable *cancel,
				   PrefPluginKind kind)
{
	PrefsPluginEntry *entry = prefs_plugin_at(kind, index);
	ActionContext *context;

	if (!entry)
	{
		done(FALSE, _("Unable to find the plugin."), data);
		return;
	}
	context = g_new0 (ActionContext, 1);
	context->kind = kind;
	context->done = done;
	context->data = data;
	if (entry->identity && entry->identity[0])
		prefs_client_plugin_configure_by_identity_async(
			plugin_client, plugin_category(kind), entry->identity,
			cancel, action_ready, context);
	else
		prefs_client_plugin_configure_async(plugin_client,
						    plugin_category(kind),
						    entry->index, cancel,
						    action_ready, context);
}

void prefs_plugin_about_async(gint index, PrefPluginAsyncDone done,
			       gpointer data, GCancellable *cancel,
			       PrefPluginKind kind)
{
	PrefsPluginEntry *entry = prefs_plugin_at(kind, index);
	ActionContext *context;

	if (!entry)
	{
		done(FALSE, _("Unable to find the plugin."), data);
		return;
	}
	context = g_new0 (ActionContext, 1);
	context->kind = kind;
	context->done = done;
	context->data = data;
	if (entry->identity && entry->identity[0])
		prefs_client_plugin_about_by_identity_async(
			plugin_client, plugin_category(kind), entry->identity,
			cancel, action_ready, context);
	else
		prefs_client_plugin_about_async(plugin_client,
						plugin_category(kind),
						entry->index, cancel,
						action_ready, context);
}

typedef struct
{
	PrefsClientResultFunc done;
	gpointer data;
	PrefPluginKind kind;
	GCancellable *cancel;
} InitContext;

static void init_next(InitContext *context);

static void init_context_free(InitContext *context)
{
	g_clear_object(&context->cancel);
	g_free(context);
}

static void init_ready(PrefsClient *client, GPtrArray *plugins,
		       const GError *error, gpointer data)
{
	InitContext *context = data;
	(void) client;

	if (error)
	{
		context->done(FALSE, error, context->data);
		init_context_free(context);
		return;
	}
	prefs_plugin_store_entries(context->kind, g_ptr_array_ref(plugins));
	if (context->kind == PREF_PLUGIN_VIS_CLIENT)
	{
		context->done(TRUE, NULL, context->data);
		init_context_free(context);
		return;
	}
	context->kind++;
	init_next(context);
}

static void init_next(InitContext *context)
{
	prefs_client_list_plugins_async(plugin_client,
					plugin_category(context->kind),
					context->cancel, init_ready,
					context);
}

void prefs_plugin_init_async(PrefsClient *client, GCancellable *cancellable,
			     PrefsClientResultFunc callback, gpointer data)
{
	InitContext *context;
	PrefPluginKind kind;

	if (!client || !callback)
		return;
	plugin_client = client;
	for (kind = PREF_PLUGIN_INPUT; kind <= PREF_PLUGIN_VIS_CLIENT; kind++)
		clear_entries(kind);
	context = g_new0 (InitContext, 1);
	context->done = callback;
	context->data = data;
	context->kind = PREF_PLUGIN_INPUT;
	context->cancel = cancellable ? g_object_ref(cancellable) : NULL;
	init_next(context);
}

GList *prefs_plugin_list(PrefPluginKind kind)
{
	return plugin_views[kind];
}

gchar *prefs_plugin_description(gpointer plugin)
{
	PrefsPluginEntry *entry = plugin;

	return g_strdup(entry && entry->description ? entry->description : "");
}

gboolean prefs_plugin_has_configure(gpointer plugin)
{
	PrefsPluginEntry *entry = plugin;

	return entry && (entry->flags & XMMS_CTRL_PLUGIN_CONFIGURABLE);
}

gboolean prefs_plugin_has_about(gpointer plugin)
{
	PrefsPluginEntry *entry = plugin;

	return entry && (entry->flags & XMMS_CTRL_PLUGIN_ABOUTABLE);
}

gboolean prefs_plugin_enabled(gint index, PrefPluginKind kind)
{
	PrefsPluginEntry *entry = prefs_plugin_at(kind, index);

	return entry && (entry->flags & XMMS_CTRL_PLUGIN_ENABLED);
}

GList *input_list(void)
{
	return prefs_plugin_list(PREF_PLUGIN_INPUT);
}

GList *output_list(void)
{
	return prefs_plugin_list(PREF_PLUGIN_OUTPUT);
}

GList *general_list(void)
{
	return prefs_plugin_list(PREF_PLUGIN_GENERAL);
}

GList *vis_list(void)
{
	return prefs_plugin_list(PREF_PLUGIN_VIS);
}

GList *effect_list(void)
{
	return prefs_plugin_list(PREF_PLUGIN_EFFECT);
}

GList *vis_client_list(void)
{
	return prefs_plugin_list(PREF_PLUGIN_VIS_CLIENT);
}
