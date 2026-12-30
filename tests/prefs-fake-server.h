/*  Fake control server for in-process Preferences tests. */
#ifndef PREFS_FAKE_SERVER_H
#define PREFS_FAKE_SERVER_H

#include <glib.h>
#include <unistd.h>

#include "../libxmms/ctrlproto.h"

#define PREFS_FAKE_PLUGIN_ENABLED (1 << 0)
#define PREFS_FAKE_PLUGIN_SELECTED (1 << 1)
#define PREFS_FAKE_PLUGIN_CONFIGURABLE (1 << 2)
#define PREFS_FAKE_PLUGIN_ABOUTABLE (1 << 3)

typedef struct
{
	gint listen_fd;
	gint hold_fd;
	gchar *path;
	gboolean stop;
	gboolean refuse_sets;
	gboolean drop_apply_reply;
	gboolean drop_apply_reply_body;
	gboolean drop_apply_changes;
	gint drop_apply_changes_from;
	gboolean hold_apply_reply;
	gboolean apply_reply_reached;
	gboolean apply_reply_released;
	gboolean apply_reply_closed;
	gboolean refuse_output;
	gboolean refuse_enable;
	gboolean legacy_batch;
	gboolean legacy_lists;
	gboolean malformed_snapshot;
	gint register_calls;
	gint list_calls;
	gint config_snapshot_calls;
	gint config_snapshot_started;
	gint plugin_batch_calls;
	gint snapshot_key_count;
	gint duplicate_snapshot_keys;
	gint mouse_snapshot_reads;
	gint mouse_get_calls;
	gint config_get_calls;
	gint config_set_calls;
	gint config_changed_sets;
	gint config_apply_calls;
	gint config_apply_edits;
	gint enable_calls;
	gint configure_calls;
	gint about_calls;
	gint output_select_calls;
	gint request_started;
	gint finished_requests;
	gint config_get_started;
	gint delay_command;
	gint delay_ms;
	gboolean hold_once;
	gint hold_command;
	gboolean hold_released;
	gint last_output_index;
	gint selected_output;
	gchar *missing_key;
	gchar *last_set_key;
	gchar *last_set_value;
	gchar *last_apply_key;
	gchar *last_apply_baseline;
	gchar *last_apply_value;
	gchar *last_identity;
	GHashTable *values;
	pthread_t thread;
	GMutex lock;
	GCond cond;
}
PrefsFakeServer;

void prefs_fake_server_start(PrefsFakeServer *fake, gint session);
void prefs_fake_server_stop(PrefsFakeServer *fake);
void prefs_fake_server_release_client(PrefsFakeServer *fake);
void prefs_fake_server_seed(PrefsFakeServer *fake);
void prefs_fake_server_mark_missing(PrefsFakeServer *fake, const gchar *key);
void prefs_fake_server_set_value(PrefsFakeServer *fake, const gchar *key,
				 const gchar *value);
void prefs_fake_server_set_delay(PrefsFakeServer *fake, gint command,
				 gint delay_ms);
void prefs_fake_server_hold_next(PrefsFakeServer *fake, gint command);
void prefs_fake_server_release_hold(PrefsFakeServer *fake);
void prefs_fake_server_hold_apply_reply(PrefsFakeServer *fake);
void prefs_fake_server_release_apply_reply(PrefsFakeServer *fake);
gboolean prefs_fake_server_apply_reply_reached(PrefsFakeServer *fake);
gboolean prefs_fake_server_apply_reply_closed(PrefsFakeServer *fake);
gchar *prefs_fake_server_get_value(PrefsFakeServer *fake, const gchar *key);
gboolean prefs_fake_server_handle_batch(PrefsFakeServer *fake, gint fd,
					guint16 command, gpointer data,
					guint32 length);
gboolean prefs_fake_server_handle_apply(PrefsFakeServer *fake, gint fd,
					gconstpointer data, guint32 length);

static inline gboolean prefs_fake_server_handle_v2_probe(
	gint fd, guint16 command, gpointer data, guint32 length)
{
	XmmsCtrlV2HelloRequest request;
	XmmsCtrlV2HelloReply reply;
	XmmsCtrlV2FrameHeader frame_header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_REPLY,
		0, 0, CMD_V2_HELLO, XMMS_CTRL_V2_HELLO_REPLY_SIZE
	};
	guint8 instance_id[XMMS_CTRL_INSTANCE_ID_SIZE];
	guint8 payload[XMMS_CTRL_V2_HELLO_REPLY_SIZE];

	if (command != CMD_PING ||
	    !xmms_ctrl_v2_probe_is_hello(data, length))
		return FALSE;
	xmms_ctrl_v2_generate_instance_id(instance_id);
	if (xmms_ctrl_v2_probe_decode(data, length, &request) &&
	    xmms_ctrl_v2_negotiate(&request,
				   XMMS_CTRL_V2_CAP_PING |
				   XMMS_CTRL_V2_CAP_PLUGIN_IDENTITIES,
				   instance_id, &reply))
	{
		xmms_ctrl_v2_hello_reply_encode(&reply, payload);
		xmms_ctrl_v2_send_frame(fd, &frame_header, payload,
					sizeof (payload));
	}
	close(fd);
	return TRUE;
}

#endif
