#ifndef XMMS_PREFS_CLIENT_H
#define XMMS_PREFS_CLIENT_H

#include <gio/gio.h>
#include <glib.h>

#define PREFS_CLIENT_ERROR (prefs_client_error_quark())

typedef enum
{
	PREFS_CLIENT_ERROR_DISCONNECTED,
	PREFS_CLIENT_ERROR_TIMEOUT,
	PREFS_CLIENT_ERROR_CANCELLED,
	PREFS_CLIENT_ERROR_DUPLICATE,
	PREFS_CLIENT_ERROR_REJECTED,
	PREFS_CLIENT_ERROR_NOT_FOUND,
	PREFS_CLIENT_ERROR_PROTOCOL,
	PREFS_CLIENT_ERROR_UNCERTAIN
} PrefsClientError;

GQuark prefs_client_error_quark(void);

typedef struct PrefsClient PrefsClient;

typedef struct
{
	guint16 index;
	guint16 category;
	guint16 flags;
	gchar *identity;
	gchar *description;
} PrefsPluginEntry;

typedef void (*PrefsClientResultFunc)(gboolean ok, const GError *error,
				      gpointer data);
typedef void (*PrefsClientRegisterFunc)(PrefsClient *client,
					const GError *error, gpointer data);
typedef void (*PrefsClientListFunc)(PrefsClient *client, GPtrArray *plugins,
				    const GError *error, gpointer data);
typedef void (*PrefsClientConfigSnapshotFunc)(PrefsClient *client,
					      GHashTable *values,
					      const GError *error,
					      gpointer data);
typedef void (*PrefsClientActionFunc)(PrefsClient *client,
				      const GError *error, gpointer data);
typedef struct
{
	gchar *section;
	gchar *key;
	gchar *value;
}
PrefsClientConfigChange;

typedef struct
{
	gchar *section;
	gchar *key;
	gchar *value;
	gchar *current;
	guint status;
	gboolean observed;
}
PrefsClientConfigApplyResult;

#define PREFS_CLIENT_APPLY_OK 0u
#define PREFS_CLIENT_APPLY_CONFLICT 1u

typedef void (*PrefsClientConfigApplyFunc)(PrefsClient *client,
					   GPtrArray *results,
					   const GError *error,
					   gpointer data);
typedef void (*PrefsClientStringFunc)(PrefsClient *client, const gchar *value,
				      const GError *error, gpointer data);
typedef void (*PrefsClientBoolFunc)(PrefsClient *client, gboolean value,
				    const GError *error, gpointer data);
typedef void (*PrefsClientIntFunc)(PrefsClient *client, gint value,
				   const GError *error, gpointer data);

PrefsClient *prefs_client_new(gint session);
void prefs_client_free(PrefsClient *client);
gint prefs_client_get_session(const PrefsClient *client);
void prefs_client_set_timeout_ms(PrefsClient *client, guint timeout_ms);
guint prefs_client_get_timeout_ms(const PrefsClient *client);
gboolean prefs_client_register(PrefsClient *client, const gchar *identity);
void prefs_client_register_async(PrefsClient *client, const gchar *identity,
				 GCancellable *cancellable,
				 PrefsClientRegisterFunc callback,
				 gpointer data);
void prefs_client_register_capabilities_async(
	PrefsClient *client, const gchar *identity,
	const gchar *capabilities, GCancellable *cancellable,
	PrefsClientRegisterFunc callback, gpointer data);
gboolean prefs_client_connected(const PrefsClient *client);
gint prefs_client_hold_fd(const PrefsClient *client);

GPtrArray *prefs_client_list_plugins(PrefsClient *client, guint16 category);
void prefs_client_list_plugins_async(PrefsClient *client, guint16 category,
				     GCancellable *cancellable,
				     PrefsClientListFunc callback,
				     gpointer data);
void prefs_client_list_plugins_batch_async(PrefsClient *client,
					   const guint16 *categories,
					   guint n_categories,
					   GCancellable *cancellable,
					   PrefsClientListFunc callback,
					   gpointer data);
void prefs_plugin_entry_free(gpointer entry);
PrefsPluginEntry *prefs_plugin_entry_copy(const PrefsPluginEntry *entry);
gboolean prefs_client_set_plugin_enabled(PrefsClient *client, guint16 category,
					 guint16 index, gboolean enabled);
void prefs_client_set_plugin_enabled_async(PrefsClient *client,
					   guint16 category, guint16 index,
					   gboolean enabled,
					   GCancellable *cancellable,
					   PrefsClientActionFunc callback,
					   gpointer data);
gboolean prefs_client_plugin_configure(PrefsClient *client, guint16 category,
				       guint16 index);
void prefs_client_plugin_configure_async(PrefsClient *client,
					 guint16 category, guint16 index,
					 GCancellable *cancellable,
					 PrefsClientActionFunc callback,
					 gpointer data);
gboolean prefs_client_plugin_about(PrefsClient *client, guint16 category,
				   guint16 index);
void prefs_client_plugin_about_async(PrefsClient *client, guint16 category,
				     guint16 index,
				     GCancellable *cancellable,
				     PrefsClientActionFunc callback,
				     gpointer data);
gboolean prefs_client_set_plugin_enabled_by_identity(
	PrefsClient *client, guint16 category, const gchar *identity,
	gboolean enabled);
void prefs_client_set_plugin_enabled_by_identity_async(
	PrefsClient *client, guint16 category, const gchar *identity,
	gboolean enabled, GCancellable *cancellable,
	PrefsClientActionFunc callback, gpointer data);
gboolean prefs_client_plugin_configure_by_identity(
	PrefsClient *client, guint16 category, const gchar *identity);
void prefs_client_plugin_configure_by_identity_async(
	PrefsClient *client, guint16 category, const gchar *identity,
	GCancellable *cancellable, PrefsClientActionFunc callback,
	gpointer data);
gboolean prefs_client_plugin_about_by_identity(
	PrefsClient *client, guint16 category, const gchar *identity);
void prefs_client_plugin_about_by_identity_async(
	PrefsClient *client, guint16 category, const gchar *identity,
	GCancellable *cancellable, PrefsClientActionFunc callback,
	gpointer data);
gboolean prefs_client_select_output(PrefsClient *client, guint16 index);
void prefs_client_select_output_async(PrefsClient *client, guint16 index,
				      GCancellable *cancellable,
				      PrefsClientActionFunc callback,
				      gpointer data);
gboolean prefs_client_select_output_by_identity(PrefsClient *client,
						const gchar *identity);
void prefs_client_select_output_by_identity_async(
	PrefsClient *client, const gchar *identity,
	GCancellable *cancellable, PrefsClientActionFunc callback,
	gpointer data);

PrefsClientConfigChange *prefs_client_config_change_new(
	const gchar *section, const gchar *key, const gchar *value);
void prefs_client_config_change_free(gpointer data);
void prefs_client_config_apply_async(PrefsClient *client,
				     GPtrArray *changes,
				     GCancellable *cancellable,
				     PrefsClientConfigApplyFunc callback,
				     gpointer data);
gboolean prefs_client_config_get_string(PrefsClient *client,
					const gchar *section,
					const gchar *key, gchar **value);
void prefs_client_config_get_string_async(PrefsClient *client,
					  const gchar *section,
					  const gchar *key,
					  GCancellable *cancellable,
					  PrefsClientStringFunc callback,
					  gpointer data);
void prefs_client_config_snapshot_async(PrefsClient *client,
					const gchar *section,
					const gchar *const *keys,
					guint n_keys,
					GCancellable *cancellable,
					PrefsClientConfigSnapshotFunc callback,
					gpointer data);
void prefs_client_config_baseline_set(PrefsClient *client,
				      const gchar *section,
				      const gchar *key,
				      const gchar *value);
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
void prefs_client_config_set_string_async(PrefsClient *client,
					  const gchar *section,
					  const gchar *key,
					  const gchar *value,
					  GCancellable *cancellable,
					  PrefsClientActionFunc callback,
					  gpointer data);
gboolean prefs_client_config_get_bool(PrefsClient *client,
				      const gchar *section, const gchar *key);
gboolean prefs_client_config_get_bool_value(PrefsClient *client,
					    const gchar *section,
					    const gchar *key,
					    gboolean *value);
void prefs_client_config_get_bool_value_async(PrefsClient *client,
					      const gchar *section,
					      const gchar *key,
					      GCancellable *cancellable,
					      PrefsClientBoolFunc callback,
					      gpointer data);
gboolean prefs_client_config_set_bool(PrefsClient *client,
				      const gchar *section, const gchar *key,
				      gboolean value);
void prefs_client_config_set_bool_async(PrefsClient *client,
					const gchar *section,
					const gchar *key, gboolean value,
					GCancellable *cancellable,
					PrefsClientActionFunc callback,
					gpointer data);
gint prefs_client_config_get_int(PrefsClient *client, const gchar *section,
				 const gchar *key);
gboolean prefs_client_config_get_int_value(PrefsClient *client,
					   const gchar *section,
					   const gchar *key,
					   gint *value);
void prefs_client_config_get_int_value_async(PrefsClient *client,
					     const gchar *section,
					     const gchar *key,
					     GCancellable *cancellable,
					     PrefsClientIntFunc callback,
					     gpointer data);
gboolean prefs_client_config_set_int(PrefsClient *client, const gchar *section,
				     const gchar *key, gint value);
void prefs_client_config_set_int_async(PrefsClient *client,
				       const gchar *section,
				       const gchar *key, gint value,
				       GCancellable *cancellable,
				       PrefsClientActionFunc callback,
				       gpointer data);

#endif
