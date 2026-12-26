#ifndef XMMS_PREFS_PLUGIN_PRIVATE_H
#define XMMS_PREFS_PLUGIN_PRIVATE_H

#include "prefs_plugin.h"

extern PrefsClient *plugin_client;

GList *input_list(void);
GList *output_list(void);
GList *general_list(void);
GList *vis_list(void);
GList *effect_list(void);
GList *vis_client_list(void);

void prefs_plugin_store_entries(PrefPluginKind kind, GPtrArray *entries);
PrefsPluginEntry *prefs_plugin_at(PrefPluginKind kind, gint index);
guint prefs_plugin_count(PrefPluginKind kind);
GList *prefs_plugin_list(PrefPluginKind kind);
gchar *prefs_plugin_description(gpointer plugin);
gboolean prefs_plugin_has_configure(gpointer plugin);
gboolean prefs_plugin_has_about(gpointer plugin);
gboolean prefs_plugin_enabled(gint index, PrefPluginKind kind);
void prefs_plugin_reload_async(PrefPluginKind kind, PrefPluginAsyncDone done,
			       gpointer data, GCancellable *cancel);
void prefs_plugin_set_enabled_async(gint index, gboolean enabled,
				    PrefPluginAsyncDone done, gpointer data,
				    GCancellable *cancel,
				    PrefPluginKind kind);
void prefs_plugin_configure_async(gint index, PrefPluginAsyncDone done,
				  gpointer data, GCancellable *cancel,
				  PrefPluginKind kind);
void prefs_plugin_about_async(gint index, PrefPluginAsyncDone done,
			      gpointer data, GCancellable *cancel,
			      PrefPluginKind kind);

#endif
