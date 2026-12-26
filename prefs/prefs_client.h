#ifndef XMMS_PREFS_CLIENT_H
#define XMMS_PREFS_CLIENT_H

#include <glib.h>

typedef struct PrefsClient PrefsClient;

typedef struct
{
	guint16 index;
	guint16 category;
	guint16 flags;
	gchar *description;
} PrefsPluginEntry;

PrefsClient *prefs_client_new(gint session);
void prefs_client_free(PrefsClient *client);
gboolean prefs_client_register(PrefsClient *client, const gchar *identity);
gboolean prefs_client_connected(const PrefsClient *client);
gint prefs_client_hold_fd(const PrefsClient *client);

GPtrArray *prefs_client_list_plugins(PrefsClient *client, guint16 category);
void prefs_plugin_entry_free(gpointer entry);
gboolean prefs_client_set_plugin_enabled(PrefsClient *client, guint16 category,
					 guint16 index, gboolean enabled);
gboolean prefs_client_plugin_configure(PrefsClient *client, guint16 category,
				       guint16 index);
gboolean prefs_client_plugin_about(PrefsClient *client, guint16 category,
				   guint16 index);
gboolean prefs_client_select_output(PrefsClient *client, guint16 index);

gboolean prefs_client_config_get_string(PrefsClient *client,
					const gchar *section,
					const gchar *key, gchar **value);
void prefs_client_config_baseline_set(PrefsClient *client,
				      const gchar *section,
				      const gchar *key,
				      const gchar *value,
				      gboolean trusted);
void prefs_client_config_baseline_set_bool(PrefsClient *client,
					   const gchar *section,
					   const gchar *key,
					   gboolean value);
void prefs_client_config_baseline_set_int(PrefsClient *client,
					  const gchar *section,
					  const gchar *key,
					  gint value);
gboolean prefs_client_config_set_string(PrefsClient *client,
					const gchar *section,
					const gchar *key, const gchar *value);
gboolean prefs_client_config_get_bool(PrefsClient *client,
				      const gchar *section, const gchar *key);
gboolean prefs_client_config_get_bool_value(PrefsClient *client,
					    const gchar *section,
					    const gchar *key,
					    gboolean *value);
gboolean prefs_client_config_set_bool(PrefsClient *client,
				      const gchar *section, const gchar *key,
				      gboolean value);
gint prefs_client_config_get_int(PrefsClient *client, const gchar *section,
				 const gchar *key);
gboolean prefs_client_config_get_int_value(PrefsClient *client,
					   const gchar *section,
					   const gchar *key,
					   gint *value);
gboolean prefs_client_config_set_int(PrefsClient *client, const gchar *section,
				     const gchar *key, gint value);

#endif
