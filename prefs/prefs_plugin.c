#include "prefs_plugin.h"

#include "libxmms/ctrlproto.h"
#include "libxmms/util.h"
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

static void store_entries(PrefPluginKind kind, GPtrArray *entries)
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
		store_entries(context->kind, g_ptr_array_ref(plugins));
	context->done(error == NULL, message, context->data);
	g_free(context);
}

static void plugin_reload_async(PrefPluginKind kind, PrefPluginAsyncDone done,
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

static PrefsPluginEntry *plugin_at(PrefPluginKind kind, gint index)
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
		entry = plugin_at(context->kind, context->index);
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

static void plugin_set_enabled_async(gint index, gboolean enabled,
				     PrefPluginAsyncDone done, gpointer data,
				     GCancellable *cancel,
				     PrefPluginKind kind)
{
	PrefsPluginEntry *entry = plugin_at(kind, index);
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
	prefs_client_set_plugin_enabled_async(plugin_client,
					      plugin_category(kind),
					      entry->index, enabled,
					      cancel, action_ready, context);
}

static void plugin_configure_async(gint index, PrefPluginAsyncDone done,
				   gpointer data, GCancellable *cancel,
				   PrefPluginKind kind)
{
	PrefsPluginEntry *entry = plugin_at(kind, index);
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
	prefs_client_plugin_configure_async(plugin_client,
					    plugin_category(kind),
					    entry->index, cancel,
					    action_ready, context);
}

static void plugin_about_async(gint index, PrefPluginAsyncDone done,
			       gpointer data, GCancellable *cancel,
			       PrefPluginKind kind)
{
	PrefsPluginEntry *entry = plugin_at(kind, index);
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
	store_entries(context->kind, g_ptr_array_ref(plugins));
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

static GList *plugin_list(PrefPluginKind kind)
{
	return plugin_views[kind];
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

static void kind_reload_async(PrefPluginKind kind, PrefPluginAsyncDone done,
			      gpointer data, GCancellable *cancel)
{
	plugin_reload_async(kind, done, data, cancel);
}

static void input_reload_async(PrefPluginAsyncDone done, gpointer data,
			       GCancellable *cancel)
{
	kind_reload_async(PREF_PLUGIN_INPUT, done, data, cancel);
}

static void vis_reload_async(PrefPluginAsyncDone done, gpointer data,
			     GCancellable *cancel)
{
	kind_reload_async(PREF_PLUGIN_VIS, done, data, cancel);
}

static void vis_client_reload_async(PrefPluginAsyncDone done, gpointer data,
				    GCancellable *cancel)
{
	kind_reload_async(PREF_PLUGIN_VIS_CLIENT, done, data, cancel);
}

static void general_reload_async(PrefPluginAsyncDone done, gpointer data,
				 GCancellable *cancel)
{
	kind_reload_async(PREF_PLUGIN_GENERAL, done, data, cancel);
}

static void effect_reload_async(PrefPluginAsyncDone done, gpointer data,
				GCancellable *cancel)
{
	kind_reload_async(PREF_PLUGIN_EFFECT, done, data, cancel);
}

static void input_set_enabled_async(gint index, gboolean enabled,
				    PrefPluginAsyncDone done, gpointer data,
				    GCancellable *cancel)
{
	plugin_set_enabled_async(index, enabled, done, data, cancel,
				 PREF_PLUGIN_INPUT);
}

static void general_set_enabled_async(gint index, gboolean enabled,
				      PrefPluginAsyncDone done, gpointer data,
				      GCancellable *cancel)
{
	plugin_set_enabled_async(index, enabled, done, data, cancel,
				 PREF_PLUGIN_GENERAL);
}

static void vis_set_enabled_async(gint index, gboolean enabled,
				  PrefPluginAsyncDone done, gpointer data,
				  GCancellable *cancel)
{
	plugin_set_enabled_async(index, enabled, done, data, cancel,
				 PREF_PLUGIN_VIS);
}

static void effect_set_enabled_async(gint index, gboolean enabled,
				     PrefPluginAsyncDone done, gpointer data,
				     GCancellable *cancel)
{
	plugin_set_enabled_async(index, enabled, done, data, cancel,
				 PREF_PLUGIN_EFFECT);
}

static void vis_client_set_enabled_async(gint index, gboolean enabled,
					 PrefPluginAsyncDone done,
					 gpointer data,
					 GCancellable *cancel)
{
	plugin_set_enabled_async(index, enabled, done, data, cancel,
				 PREF_PLUGIN_VIS_CLIENT);
}

static void input_configure_async(gint index, PrefPluginAsyncDone done,
				  gpointer data, GCancellable *cancel)
{
	plugin_configure_async(index, done, data, cancel, PREF_PLUGIN_INPUT);
}

static void general_configure_async(gint index, PrefPluginAsyncDone done,
				    gpointer data, GCancellable *cancel)
{
	plugin_configure_async(index, done, data, cancel,
			       PREF_PLUGIN_GENERAL);
}

static void vis_configure_async(gint index, PrefPluginAsyncDone done,
				gpointer data, GCancellable *cancel)
{
	plugin_configure_async(index, done, data, cancel, PREF_PLUGIN_VIS);
}

static void effect_configure_async(gint index, PrefPluginAsyncDone done,
				   gpointer data, GCancellable *cancel)
{
	plugin_configure_async(index, done, data, cancel,
			       PREF_PLUGIN_EFFECT);
}

static void vis_client_configure_async(gint index, PrefPluginAsyncDone done,
				       gpointer data, GCancellable *cancel)
{
	plugin_configure_async(index, done, data, cancel,
			       PREF_PLUGIN_VIS_CLIENT);
}

static void output_configure_async(gint index, PrefPluginAsyncDone done,
				   gpointer data, GCancellable *cancel)
{
	plugin_configure_async(index, done, data, cancel,
			       PREF_PLUGIN_OUTPUT);
}

static void input_about_async(gint index, PrefPluginAsyncDone done,
			      gpointer data, GCancellable *cancel)
{
	plugin_about_async(index, done, data, cancel, PREF_PLUGIN_INPUT);
}

static void general_about_async(gint index, PrefPluginAsyncDone done,
				gpointer data, GCancellable *cancel)
{
	plugin_about_async(index, done, data, cancel, PREF_PLUGIN_GENERAL);
}

static void vis_about_async(gint index, PrefPluginAsyncDone done,
			    gpointer data, GCancellable *cancel)
{
	plugin_about_async(index, done, data, cancel, PREF_PLUGIN_VIS);
}

static void effect_about_async(gint index, PrefPluginAsyncDone done,
			       gpointer data, GCancellable *cancel)
{
	plugin_about_async(index, done, data, cancel, PREF_PLUGIN_EFFECT);
}

static void vis_client_about_async(gint index, PrefPluginAsyncDone done,
				   gpointer data, GCancellable *cancel)
{
	plugin_about_async(index, done, data, cancel,
			   PREF_PLUGIN_VIS_CLIENT);
}

static void output_about_async(gint index, PrefPluginAsyncDone done,
			       gpointer data, GCancellable *cancel)
{
	plugin_about_async(index, done, data, cancel, PREF_PLUGIN_OUTPUT);
}

static gint output_current(void)
{
	PrefsPluginEntry *entry;
	guint i;

	if (!plugin_entries[PREF_PLUGIN_OUTPUT])
		return -1;
	for (i = 0; i < plugin_entries[PREF_PLUGIN_OUTPUT]->len; i++)
	{
		entry = g_ptr_array_index(plugin_entries[PREF_PLUGIN_OUTPUT], i);
		if (entry->flags & XMMS_CTRL_PLUGIN_SELECTED)
			return i;
	}
	return -1;
}

typedef struct
{
	gint index;
	PrefPluginAsyncDone done;
	gpointer data;
} OutputCommitContext;

static void output_commit_ready(PrefsClient *client, const GError *error,
				gpointer data)
{
	OutputCommitContext *context = data;
	PrefsPluginEntry *entry;
	PrefsPluginEntry *other;
	guint i;
	const gchar *message = error ? error->message : NULL;
	(void) client;

	if (!error)
	{
		entry = plugin_at(PREF_PLUGIN_OUTPUT, context->index);
		if (!entry)
			message = _("Unable to find the plugin.");
		else
		{
			for (i = 0;
			     i < plugin_entries[PREF_PLUGIN_OUTPUT]->len; i++)
			{
				other = g_ptr_array_index(
					plugin_entries[PREF_PLUGIN_OUTPUT], i);
				other->flags &= ~XMMS_CTRL_PLUGIN_SELECTED;
			}
			entry->flags |= XMMS_CTRL_PLUGIN_SELECTED;
		}
	}
	context->done(message == NULL, message, context->data);
	g_free(context);
}

static void output_commit_async(gint index, PrefPluginAsyncDone done,
				gpointer data, GCancellable *cancel)
{
	PrefsPluginEntry *entry = plugin_at(PREF_PLUGIN_OUTPUT, index);
	OutputCommitContext *context;

	if (!entry)
	{
		done(FALSE, _("Unable to find the plugin."), data);
		return;
	}
	context = g_new0 (OutputCommitContext, 1);
	context->index = index;
	context->done = done;
	context->data = data;
	prefs_client_select_output_async(plugin_client, entry->index,
					 cancel, output_commit_ready,
					 context);
}

static void plugin_error(const gchar *message)
{
	xmms_show_message(_("Preferences"), (gchar *) message, _("OK"),
			  FALSE, NULL, NULL);
}

static gboolean input_enabled(gint index);
static gboolean general_enabled(gint index);
static gboolean vis_enabled(gint index);
static gboolean vis_client_enabled(gint index);
static gboolean effect_enabled(gint index);

static const PrefPluginOps input_ops = {
	.frame_title = N_("Input Plugins"),
	.list_spacing = 5,
	.list_height = 160,
	.container = PREF_CONTAINER_LIST,
	.marker = PREF_MARK_DISABLED,
	.has_enable = TRUE,
	.list = input_list,
	.reload_async = input_reload_async,
	.description = plugin_description,
	.has_configure = plugin_has_configure,
	.has_about = plugin_has_about,
	.enabled = input_enabled,
	.set_enabled_async = input_set_enabled_async,
	.configure_async = input_configure_async,
	.about_async = input_about_async,
	.error = plugin_error,
};

static gboolean input_enabled(gint index)
{
	return plugin_enabled(index, PREF_PLUGIN_INPUT);
}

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
	.configure_async = output_configure_async,
	.about_async = output_about_async,
	.current = output_current,
	.commit_async = output_commit_async,
	.error = plugin_error,
};

static const PrefPluginOps general_ops = {
	.frame_title = N_("General Plugins"),
	.list_spacing = 10,
	.list_height = 160,
	.container = PREF_CONTAINER_LIST,
	.marker = PREF_MARK_ENABLED,
	.has_enable = TRUE,
	.list = general_list,
	.reload_async = general_reload_async,
	.description = plugin_description,
	.has_configure = plugin_has_configure,
	.has_about = plugin_has_about,
	.enabled = general_enabled,
	.set_enabled_async = general_set_enabled_async,
	.configure_async = general_configure_async,
	.about_async = general_about_async,
	.error = plugin_error,
};

static gboolean general_enabled(gint index)
{
	return plugin_enabled(index, PREF_PLUGIN_GENERAL);
}

static const PrefPluginOps vis_ops = {
	.frame_title = N_("Visualization Plugins"),
	.list_spacing = 10,
	.list_height = 150,
	.container = PREF_CONTAINER_LIST,
	.marker = PREF_MARK_ENABLED,
	.has_enable = TRUE,
	.external_actions = TRUE,
	.list = vis_list,
	.reload_async = vis_reload_async,
	.description = plugin_description,
	.has_configure = plugin_has_configure,
	.has_about = plugin_has_about,
	.enabled = vis_enabled,
	.set_enabled_async = vis_set_enabled_async,
	.configure_async = vis_configure_async,
	.about_async = vis_about_async,
	.error = plugin_error,
};

static gboolean vis_enabled(gint index)
{
	return plugin_enabled(index, PREF_PLUGIN_VIS);
}

static const PrefPluginOps vis_client_ops = {
	.frame_title = N_("Wayland visualization plugins"),
	.list_spacing = 10,
	.list_height = 150,
	.container = PREF_CONTAINER_LIST,
	.marker = PREF_MARK_NONE,
	.has_enable = TRUE,
	.external_actions = TRUE,
	.list = vis_client_list,
	.reload_async = vis_client_reload_async,
	.description = plugin_description,
	.has_configure = plugin_has_configure,
	.has_about = plugin_has_about,
	.enabled = vis_client_enabled,
	.set_enabled_async = vis_client_set_enabled_async,
	.configure_async = vis_client_configure_async,
	.about_async = vis_client_about_async,
	.error = plugin_error,
};

static gboolean vis_client_enabled(gint index)
{
	return plugin_enabled(index, PREF_PLUGIN_VIS_CLIENT);
}

static const PrefPluginOps effect_ops = {
	.frame_title = N_("Effects Plugins"),
	.list_spacing = 10,
	.list_height = 160,
	.container = PREF_CONTAINER_LIST,
	.marker = PREF_MARK_ENABLED,
	.has_enable = TRUE,
	.list = effect_list,
	.reload_async = effect_reload_async,
	.description = plugin_description,
	.has_configure = plugin_has_configure,
	.has_about = plugin_has_about,
	.enabled = effect_enabled,
	.set_enabled_async = effect_set_enabled_async,
	.configure_async = effect_configure_async,
	.about_async = effect_about_async,
	.error = plugin_error,
};

static gboolean effect_enabled(gint index)
{
	return plugin_enabled(index, PREF_PLUGIN_EFFECT);
}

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
