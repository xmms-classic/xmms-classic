#include "prefs_plugin_private.h"

#include "libxmms/ctrlproto.h"
#include "i18n.h"
#include "libxmms/util.h"

static void kind_reload_async(PrefPluginKind kind, PrefPluginAsyncDone done,
			      gpointer data, GCancellable *cancel)
{
	prefs_plugin_reload_async(kind, done, data, cancel);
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
	prefs_plugin_set_enabled_async(index, enabled, done, data, cancel,
				 PREF_PLUGIN_INPUT);
}

static void general_set_enabled_async(gint index, gboolean enabled,
				      PrefPluginAsyncDone done, gpointer data,
				      GCancellable *cancel)
{
	prefs_plugin_set_enabled_async(index, enabled, done, data, cancel,
				 PREF_PLUGIN_GENERAL);
}

static void vis_set_enabled_async(gint index, gboolean enabled,
				  PrefPluginAsyncDone done, gpointer data,
				  GCancellable *cancel)
{
	prefs_plugin_set_enabled_async(index, enabled, done, data, cancel,
				 PREF_PLUGIN_VIS);
}

static void effect_set_enabled_async(gint index, gboolean enabled,
				     PrefPluginAsyncDone done, gpointer data,
				     GCancellable *cancel)
{
	prefs_plugin_set_enabled_async(index, enabled, done, data, cancel,
				 PREF_PLUGIN_EFFECT);
}

static void vis_client_set_enabled_async(gint index, gboolean enabled,
					 PrefPluginAsyncDone done,
					 gpointer data,
					 GCancellable *cancel)
{
	prefs_plugin_set_enabled_async(index, enabled, done, data, cancel,
				 PREF_PLUGIN_VIS_CLIENT);
}

static void input_configure_async(gint index, PrefPluginAsyncDone done,
				  gpointer data, GCancellable *cancel)
{
	prefs_plugin_configure_async(index, done, data, cancel, PREF_PLUGIN_INPUT);
}

static void general_configure_async(gint index, PrefPluginAsyncDone done,
				    gpointer data, GCancellable *cancel)
{
	prefs_plugin_configure_async(index, done, data, cancel,
			       PREF_PLUGIN_GENERAL);
}

static void vis_configure_async(gint index, PrefPluginAsyncDone done,
				gpointer data, GCancellable *cancel)
{
	prefs_plugin_configure_async(index, done, data, cancel, PREF_PLUGIN_VIS);
}

static void effect_configure_async(gint index, PrefPluginAsyncDone done,
				   gpointer data, GCancellable *cancel)
{
	prefs_plugin_configure_async(index, done, data, cancel,
			       PREF_PLUGIN_EFFECT);
}

static void vis_client_configure_async(gint index, PrefPluginAsyncDone done,
				       gpointer data, GCancellable *cancel)
{
	prefs_plugin_configure_async(index, done, data, cancel,
			       PREF_PLUGIN_VIS_CLIENT);
}

static void output_configure_async(gint index, PrefPluginAsyncDone done,
				   gpointer data, GCancellable *cancel)
{
	prefs_plugin_configure_async(index, done, data, cancel,
			       PREF_PLUGIN_OUTPUT);
}

static void input_about_async(gint index, PrefPluginAsyncDone done,
			      gpointer data, GCancellable *cancel)
{
	prefs_plugin_about_async(index, done, data, cancel, PREF_PLUGIN_INPUT);
}

static void general_about_async(gint index, PrefPluginAsyncDone done,
				gpointer data, GCancellable *cancel)
{
	prefs_plugin_about_async(index, done, data, cancel, PREF_PLUGIN_GENERAL);
}

static void vis_about_async(gint index, PrefPluginAsyncDone done,
			    gpointer data, GCancellable *cancel)
{
	prefs_plugin_about_async(index, done, data, cancel, PREF_PLUGIN_VIS);
}

static void effect_about_async(gint index, PrefPluginAsyncDone done,
			       gpointer data, GCancellable *cancel)
{
	prefs_plugin_about_async(index, done, data, cancel, PREF_PLUGIN_EFFECT);
}

static void vis_client_about_async(gint index, PrefPluginAsyncDone done,
				   gpointer data, GCancellable *cancel)
{
	prefs_plugin_about_async(index, done, data, cancel,
			   PREF_PLUGIN_VIS_CLIENT);
}

static void output_about_async(gint index, PrefPluginAsyncDone done,
			       gpointer data, GCancellable *cancel)
{
	prefs_plugin_about_async(index, done, data, cancel, PREF_PLUGIN_OUTPUT);
}

static gint output_current(void)
{
	PrefsPluginEntry *entry;
	guint i;

	for (i = 0; i < prefs_plugin_count(PREF_PLUGIN_OUTPUT); i++)
	{
		entry = prefs_plugin_at(PREF_PLUGIN_OUTPUT, (gint) i);
		if (entry->flags & XMMS_CTRL_PLUGIN_SELECTED)
			return (gint) i;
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
		entry = prefs_plugin_at(PREF_PLUGIN_OUTPUT, context->index);
		if (!entry)
			message = _("Unable to find the plugin.");
		else
		{
			for (i = 0;
			     i < prefs_plugin_count(PREF_PLUGIN_OUTPUT); i++)
			{
				other = prefs_plugin_at(PREF_PLUGIN_OUTPUT,
							(gint) i);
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
	PrefsPluginEntry *entry = prefs_plugin_at(PREF_PLUGIN_OUTPUT, index);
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
	.description = prefs_plugin_description,
	.has_configure = prefs_plugin_has_configure,
	.has_about = prefs_plugin_has_about,
	.enabled = input_enabled,
	.set_enabled_async = input_set_enabled_async,
	.configure_async = input_configure_async,
	.about_async = input_about_async,
	.error = plugin_error,
};

static gboolean input_enabled(gint index)
{
	return prefs_plugin_enabled(index, PREF_PLUGIN_INPUT);
}

static const PrefPluginOps output_ops = {
	.frame_title = N_("Output Plugin"),
	.list_spacing = 10,
	.container = PREF_CONTAINER_DROPDOWN,
	.marker = PREF_MARK_NONE,
	.deferred_commit = TRUE,
	.list = output_list,
	.description = prefs_plugin_description,
	.has_configure = prefs_plugin_has_configure,
	.has_about = prefs_plugin_has_about,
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
	.description = prefs_plugin_description,
	.has_configure = prefs_plugin_has_configure,
	.has_about = prefs_plugin_has_about,
	.enabled = general_enabled,
	.set_enabled_async = general_set_enabled_async,
	.configure_async = general_configure_async,
	.about_async = general_about_async,
	.error = plugin_error,
};

static gboolean general_enabled(gint index)
{
	return prefs_plugin_enabled(index, PREF_PLUGIN_GENERAL);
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
	.description = prefs_plugin_description,
	.has_configure = prefs_plugin_has_configure,
	.has_about = prefs_plugin_has_about,
	.enabled = vis_enabled,
	.set_enabled_async = vis_set_enabled_async,
	.configure_async = vis_configure_async,
	.about_async = vis_about_async,
	.error = plugin_error,
};

static gboolean vis_enabled(gint index)
{
	return prefs_plugin_enabled(index, PREF_PLUGIN_VIS);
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
	.description = prefs_plugin_description,
	.has_configure = prefs_plugin_has_configure,
	.has_about = prefs_plugin_has_about,
	.enabled = vis_client_enabled,
	.set_enabled_async = vis_client_set_enabled_async,
	.configure_async = vis_client_configure_async,
	.about_async = vis_client_about_async,
	.error = plugin_error,
};

static gboolean vis_client_enabled(gint index)
{
	return prefs_plugin_enabled(index, PREF_PLUGIN_VIS_CLIENT);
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
	.description = prefs_plugin_description,
	.has_configure = prefs_plugin_has_configure,
	.has_about = prefs_plugin_has_about,
	.enabled = effect_enabled,
	.set_enabled_async = effect_set_enabled_async,
	.configure_async = effect_configure_async,
	.about_async = effect_about_async,
	.error = plugin_error,
};

static gboolean effect_enabled(gint index)
{
	return prefs_plugin_enabled(index, PREF_PLUGIN_EFFECT);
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
