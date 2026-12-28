#ifndef XMMS_PREFS_CLIENT_PRIVATE_H
#define XMMS_PREFS_CLIENT_PRIVATE_H

#include "prefs_client.h"

#include "libxmms/ctrlproto.h"

typedef struct
{
	gpointer reply;
	guint32 reply_length;
	gint fd;
	gboolean skipped;
	gboolean sent;
	GError *error;
} PrefsClientRawResult;

typedef struct
{
	guint16 command;
	const guchar *argument;
	guint32 length;
	gboolean keep_fd;
	const gchar *baseline_section;
	const gchar *baseline_key;
	const gchar *baseline_value;
} PrefsClientRequestSpec;

typedef void (*PrefsClientRawCallback)(PrefsClient *client,
				       PrefsClientRawResult *result,
				       gpointer data);

struct PrefsClient
{
	gint session;
	gint hold_fd;
	GHashTable *baseline;
	GMutex baseline_lock;
	GMutex request_lock;
	GCond request_cond;
	gboolean request_busy;
	gint queued_requests;
	gint pending_requests;
	GMutex state_lock;
	GCancellable *cancel;
	gint ref_count;
	gboolean closing;
	guint timeout_ms;
};

void prefs_client_set_error(GError **error, PrefsClientError code,
			    const gchar *text);
gchar *prefs_client_config_identity(const gchar *section, const gchar *key);
gboolean prefs_client_status_ok(gconstpointer data, guint32 length);
gboolean prefs_client_parse_status(gconstpointer data, guint32 length,
				   GError **error,
				   PrefsClientError rejected);
gboolean prefs_client_append_string(GByteArray *array, const gchar *value);
void prefs_client_raw_result_free(gpointer data);
PrefsClient *prefs_client_ref(PrefsClient *client);
void prefs_client_unref(PrefsClient *client);
gboolean prefs_client_acquire_request_slot(PrefsClient *client,
					   GCancellable *user,
					   gint64 deadline, GError **error);
void prefs_client_release_request_slot(PrefsClient *client);
PrefsClientRawResult *prefs_client_execute_request(
	PrefsClient *client, const PrefsClientRequestSpec *spec,
	GCancellable *user, gint64 deadline);
void prefs_client_action_async(PrefsClient *client, guint16 command,
				const void *argument, guint32 length,
				GCancellable *cancellable,
				PrefsClientActionFunc callback, gpointer data,
				PrefsClientError rejected,
				const gchar *baseline_section,
				const gchar *baseline_key,
				const gchar *baseline_value);
void prefs_client_async_request(PrefsClient *client, guint16 command,
				const void *argument, guint32 length,
				gboolean keep_fd,
				const gchar *baseline_section,
				const gchar *baseline_key,
				const gchar *baseline_value,
				GCancellable *cancellable,
				PrefsClientRawCallback callback,
				gpointer data);
void prefs_client_async_failure_list(PrefsClient *client,
				     PrefsClientListFunc callback,
				     gpointer data, PrefsClientError code,
				     const gchar *text);
void prefs_client_async_failure_snapshot(PrefsClient *client,
					 PrefsClientConfigSnapshotFunc callback,
					 gpointer data,
					 PrefsClientError code,
					 const gchar *text);
void prefs_client_async_apply_result(PrefsClient *client, GPtrArray *results,
				     const GError *error,
				     PrefsClientConfigApplyFunc callback,
				     gpointer data);
gboolean prefs_client_send_status(PrefsClient *client, guint16 command,
				    const void *argument, guint32 length);
GPtrArray *prefs_client_parse_plugin_list(gconstpointer reply,
					   guint32 reply_length,
					   GError **error);
GPtrArray *prefs_client_parse_plugin_list_identities(gconstpointer reply,
						      guint32 reply_length,
						      GError **error);
gboolean prefs_client_sync_request(PrefsClient *client, guint16 command,
				   const void *argument, guint32 length,
				   const gchar *baseline_section,
				   const gchar *baseline_key,
				   const gchar *baseline_value,
				   gpointer *reply, guint32 *reply_length,
				   gint *keep_fd);

#endif
