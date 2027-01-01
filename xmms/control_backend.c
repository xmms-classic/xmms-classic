/*  XMMS - Cross-platform multimedia player
 *
 *  Backend for the control-client protocol (main thread only).
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "xmms.h"
#include "control_backend.h"
#include "control_plugins.h"
#include "control_subscriptions.h"
#include "playback_notify.h"
#include "vis_host_control.h"
#include "vis_frame.h"
#include "vis_frame_request.h"
#include "vis_stream_hub.h"
#include "prefs_config.h"
#include "config_save.h"
#include "libxmms/configfile.h"
#include "libxmms/trace.h"

G_STATIC_ASSERT(XMMS_CTRL_VIS_PCM_SAMPLES == VIS_FRAME_PCM_SAMPLES);
G_STATIC_ASSERT(XMMS_CTRL_VIS_FREQ_BINS == VIS_FRAME_FREQ_BINS);

static gboolean core_config_get(gpointer data, const gchar *section,
				const gchar *key, gchar **value)
{
	ConfigFile *cfgfile;
	gchar *pending = NULL;
	gboolean found;

	(void) data;
	if (prefs_config_get(section, key, value))
		return TRUE;
	if (config_save_get_update(section, key, &pending))
	{
		if (!pending)
			return FALSE;
		*value = pending;
		return TRUE;
	}
	cfgfile = xmms_cfg_open_default_file();
	found = xmms_cfg_read_string(cfgfile, (gchar *) section,
				     (gchar *) key, value);
	xmms_cfg_free(cfgfile);
	return found;
}

static gboolean core_config_set(gpointer data, const gchar *section,
				const gchar *key, const gchar *value)
{
	XmmsCfgChange change = { section, key, value };

	(void) data;
	if (prefs_config_known(section, key))
		return prefs_config_set(section, key, value);
	return xmms_cfg_apply_default_changes(&change, 1);
}

static gboolean core_config_apply(gpointer data,
				  const XmmsCtrlConfigEdit *edits,
				  guint n_edits, guint8 *statuses)
{
	PrefsConfigEdit converted[XMMS_CONFIG_APPLY_MAX];
	guint i;

	(void) data;
	if (!edits || !statuses || n_edits > XMMS_CONFIG_APPLY_MAX)
		return FALSE;
	for (i = 0; i < n_edits; i++)
	{
		converted[i].section = edits[i].section;
		converted[i].key = edits[i].key;
		converted[i].baseline = edits[i].baseline;
		converted[i].value = edits[i].value;
	}
	return prefs_config_apply(converted, n_edits, statuses);
}

static gboolean core_vis_frame_serial(gpointer data,
				      const XmmsCtrlVisRequest *request,
				      XmmsCtrlVisFrame *frame, guint64 *serial)
{
	gboolean want_pcm = (request->wants & XMMS_CTRL_VIS_WANT_PCM) != 0;
	gboolean want_freq = (request->wants & XMMS_CTRL_VIS_WANT_FREQ) != 0;
	gint pcm_channels = CLAMP(request->pcm_channels, 1, 2);
	gint freq_channels = CLAMP(request->freq_channels, 1, 2);
	gint64 started = xmms_trace_enabled() ? g_get_monotonic_time() : 0;

	(void) data;
	if (serial)
		*serial = 0;
	if (!want_pcm && !want_freq)
	{
		frame->pcm_channels = 0;
		frame->freq_channels = 0;
		frame->flags = 0;
		return FALSE;
	}
	frame->pcm_channels = want_pcm ? pcm_channels : 0;
	frame->freq_channels = want_freq ? freq_channels : 0;
	if (!get_input_playing() ||
	    !vis_frame_serve_request_serial(input_get_time(), request, frame,
					    serial))
	{
		frame->flags = 0;
		if (serial)
			*serial = 0;
		return FALSE;
	}
	/* The served frame is the socket delivery half of the hosted
	 * vis path; the client's own wait is traced on its side. */
	xmms_trace_stage_waited("vis.socket-serve", started);
	return TRUE;
}

static gboolean core_vis_frame(gpointer data,
			       const XmmsCtrlVisRequest *request,
			       XmmsCtrlVisFrame *frame)
{
	return core_vis_frame_serial(data, request, frame, NULL);
}

static gboolean core_vis_stream_sample(gpointer data,
				       const XmmsCtrlVisStreamRequest *request,
				       XmmsCtrlVisStreamFrame *sample)
{
	XmmsCtrlVisRequest legacy = {
		request->wants, request->pcm_channels, request->freq_channels,
		request->title_revision
	};
	gint time_ms;
	guint64 serial = 0;

	(void) data;
	time_ms = input_get_time();
	sample->playback_id = playlist_notify_playback_id();
	sample->time_ms = time_ms > 0 ? (guint32) time_ms : 0;
	core_vis_frame_serial(NULL, &legacy, &sample->frame, &serial);
	sample->serial = serial;
	if (request->title_revision)
		sample->title_revision = vis_frame_read_title(
			request->title_revision, sample->title,
			sizeof (sample->title));
	return TRUE;
}

static XmmsCtrlRegistry *ctrl_registry;
static XmmsCtrlSubscriptions *ctrl_subscriptions;
static VisStreamHub *vis_stream;
static guint metadata_listener;
static guint position_listener;
static guint state_listener;
static guint transition_listener;

static gboolean core_playback_snapshot(gpointer data,
				       XmmsCtrlPlaybackSnapshot *snapshot)
{
	gint volume_left = 0;
	gint volume_right = 0;
	gint pos;
	gint time_ms;
	gchar *title = NULL;

	(void) data;
	memset(snapshot, 0, sizeof (*snapshot));
	snapshot->playback_id = playlist_notify_playback_id();
	pos = get_playlist_position();
	snapshot->playlist_pos = pos > 0 ? (guint32) pos : 0;
	snapshot->playlist_length = get_playlist_length() > 0 ?
		(guint32) get_playlist_length() : 0;
	if (get_input_playing())
		snapshot->state = get_input_paused() ?
			XMMS_CTRL_PLAYBACK_PAUSED :
			XMMS_CTRL_PLAYBACK_PLAYING;
	else
		snapshot->state = XMMS_CTRL_PLAYBACK_STOPPED;
	time_ms = input_get_time();
	snapshot->time_ms = time_ms > 0 ? (guint32) time_ms : 0;
	if (cfg.repeat)
		snapshot->flags |= XMMS_CTRL_PLAYBACK_FLAG_REPEAT;
	if (cfg.shuffle)
		snapshot->flags |= XMMS_CTRL_PLAYBACK_FLAG_SHUFFLE;
	if (!cfg.no_playlist_advance)
		snapshot->flags |= XMMS_CTRL_PLAYBACK_FLAG_ADVANCE;
	input_get_volume(&volume_left, &volume_right);
	snapshot->volume_left = CLAMP(volume_left, 0, 100);
	snapshot->volume_right = CLAMP(volume_right, 0, 100);
	if (pos >= 0 && pos < get_playlist_length())
	{
		title = playlist_get_songtitle(pos);
		if (title)
			g_strlcpy(snapshot->title, title,
				  sizeof (snapshot->title));
		g_free(title);
	}
	return TRUE;
}

static void core_subscription_metadata(const PlaylistNotifyMetadata *metadata,
				       gpointer data)
{
	(void) metadata;
	(void) data;
	xmms_ctrl_subscriptions_publish_playback(ctrl_subscriptions);
}

static void core_subscription_position(const PlaylistNotifyPosition *position,
				       gpointer data)
{
	(void) data;
	if (position)
		xmms_ctrl_subscriptions_publish_position(ctrl_subscriptions,
							 position->playback_id,
							 (guint32) MAX(position->time_ms, 0));
}

static void core_subscription_state(const PlaylistNotifyState *state,
				    gpointer data)
{
	(void) state;
	(void) data;
	xmms_ctrl_subscriptions_publish_playback(ctrl_subscriptions);
}

static void core_subscription_transition(
	const PlaylistNotifyTransition *transition, gpointer data)
{
	(void) transition;
	(void) data;
	xmms_ctrl_subscriptions_publish_playback(ctrl_subscriptions);
}

static gboolean core_subscribe(gpointer data, gint fd, guint32 interests,
			       GByteArray **reply)
{
	(void) data;
	return xmms_ctrl_subscriptions_subscribe(ctrl_subscriptions, fd,
						 interests, reply);
}

static gboolean core_unsubscribe(gpointer data, gint fd)
{
	(void) data;
	xmms_ctrl_subscriptions_unsubscribe(ctrl_subscriptions, fd);
	return TRUE;
}

static gboolean core_playback_snapshot_reply(gpointer data, GByteArray **reply)
{
	(void) data;
	return xmms_ctrl_subscriptions_snapshot(ctrl_subscriptions, reply);
}

static GPtrArray *core_plugin_state_list(gpointer data)
{
	GPtrArray *all = g_ptr_array_new();
	guint16 category;
	(void) data;
	for (category = XMMS_CTRL_PLUGIN_INPUT;
	     category <= XMMS_CTRL_PLUGIN_VIS_CLIENT; category++)
	{
		GPtrArray *part = core_plugin_list(NULL, category);
		if (!part)
			continue;
		while (part->len > 0)
			g_ptr_array_add(all,
					g_ptr_array_steal_index(part, 0));
		g_ptr_array_unref(part);
	}
	g_ptr_array_set_free_func(all, xmms_ctrl_plugin_info_free);
	return all;
}

static gboolean core_plugin_state_snapshot_reply(gpointer data,
						 GByteArray **reply)
{
	(void) data;
	return xmms_ctrl_subscriptions_plugin_snapshot(
		ctrl_subscriptions, reply);
}

static const XmmsCtrlBackend core_backend = {
	.user_data = NULL,
	.list_plugins = core_plugin_list,
	.set_plugin_enabled = core_plugin_set_enabled,
	.plugin_configure = core_plugin_configure,
	.plugin_about = core_plugin_about,
	.select_output = core_select_output,
	.config_get = core_config_get,
	.config_set = core_config_set,
	.config_apply = core_config_apply,
	.vis_frame = core_vis_frame,
	.vis_title = vis_frame_read_title,
	.subscribe = core_subscribe,
	.unsubscribe = core_unsubscribe,
	.playback_snapshot = core_playback_snapshot_reply,
	.plugin_state_snapshot = core_plugin_state_snapshot_reply,
};

const XmmsCtrlBackend *ctrlsocket_backend(void)
{
	return &core_backend;
}

void ctrlsocket_backend_init(XmmsCtrlOutbox *outbox)
{
	ctrl_registry = xmms_ctrl_registry_new();
	xmms_ctrl_registry_set_outbox(ctrl_registry, outbox);
	vis_stream = vis_stream_hub_new(core_vis_stream_sample, NULL);
	ctrl_subscriptions = xmms_ctrl_subscriptions_new(outbox);
	xmms_ctrl_subscriptions_set_provider(ctrl_subscriptions,
					     core_playback_snapshot, NULL);
	xmms_ctrl_subscriptions_set_plugin_provider(
		ctrl_subscriptions, core_plugin_state_list, NULL);
	metadata_listener = playlist_notify_add_metadata_listener(
		core_subscription_metadata, NULL);
	position_listener = playlist_notify_add_position_listener(
		core_subscription_position, NULL);
	state_listener = playlist_notify_add_state_listener(
		core_subscription_state, NULL);
	transition_listener = playlist_notify_add_transition_listener(
		core_subscription_transition, NULL);
	vis_host_control_init();
}

static GByteArray *client_event_frame(guint32 command, const void *payload,
				      guint32 length)
{
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_EVENT,
		0, 0, command, length
	};
	GByteArray *frame = NULL;

	if (!xmms_ctrl_v2_frame_encode(&header, payload, length, &frame))
		return NULL;
	return frame;
}

void ctrlsocket_backend_shutdown_notify(void)
{
	XmmsCtrlShutdownEvent event = { XMMS_CTRL_SHUTDOWN_INTENTIONAL, 0 };
	guint8 payload[XMMS_CTRL_SHUTDOWN_EVENT_SIZE];
	GByteArray *frame;

	xmms_ctrl_subscriptions_publish_shutdown(ctrl_subscriptions,
						 event.reason);
	if (!ctrl_registry)
		return;
	xmms_ctrl_registry_reap(ctrl_registry);
	xmms_ctrl_v2_shutdown_event_encode(&event, payload);
	frame = client_event_frame(CMD_SHUTDOWN_EVENT, payload,
				   sizeof (payload));
	if (frame)
	{
		xmms_ctrl_registry_broadcast(ctrl_registry,
					     XMMS_CTRL_CLIENT_CAP_INBAND,
					     frame->data, frame->len);
		g_byte_array_free(frame, TRUE);
	}
}

void ctrlsocket_backend_client_closed(gint fd)
{
	vis_stream_hub_unsubscribe(vis_stream, fd);
	vis_frame_set_stream_clients(vis_stream_hub_client_count(vis_stream));
	xmms_ctrl_subscriptions_remove_fd(ctrl_subscriptions, fd);
}

void ctrlsocket_backend_plugins_changed(void)
{
	xmms_ctrl_subscriptions_publish_plugins(ctrl_subscriptions);
}

gboolean ctrlsocket_vis_stream_subscribe(
	gint fd, guint32 request_id, const XmmsCtrlVisStreamRequest *request)
{
	gboolean ok = vis_stream_hub_subscribe(vis_stream, fd, request_id,
		request, g_get_monotonic_time());

	vis_frame_set_stream_clients(vis_stream_hub_client_count(vis_stream));
	return ok;
}

gboolean ctrlsocket_vis_stream_is_active(gint fd)
{
	return vis_stream_hub_has_client(vis_stream, fd);
}

void ctrlsocket_vis_stream_tick(void)
{
	vis_stream_hub_tick(vis_stream, g_get_monotonic_time());
	vis_frame_set_stream_clients(vis_stream_hub_client_count(vis_stream));
}

gint ctrlsocket_vis_stream_wait_ms(void)
{
	return vis_stream_hub_wait_ms(vis_stream, g_get_monotonic_time());
}

void ctrlsocket_backend_shutdown(void)
{
	playlist_notify_remove_metadata_listener(metadata_listener);
	playlist_notify_remove_position_listener(position_listener);
	playlist_notify_remove_state_listener(state_listener);
	playlist_notify_remove_transition_listener(transition_listener);
	metadata_listener = 0;
	position_listener = 0;
	state_listener = 0;
	transition_listener = 0;
	xmms_ctrl_subscriptions_free(ctrl_subscriptions);
	ctrl_subscriptions = NULL;
	vis_stream_hub_free(vis_stream);
	vis_stream = NULL;
	xmms_ctrl_registry_set_outbox(ctrl_registry, NULL);
	xmms_ctrl_registry_free(ctrl_registry);
	ctrl_registry = NULL;
	vis_host_control_shutdown();
}

void ctrlsocket_backend_reap(void)
{
	xmms_ctrl_registry_reap(ctrl_registry);
}

gboolean ctrlsocket_client_registered(const gchar *identity)
{
	if (!ctrl_registry)
		return FALSE;
	xmms_ctrl_registry_reap(ctrl_registry);
	return xmms_ctrl_registry_holds(ctrl_registry, identity);
}

void ctrlsocket_registration_replied(gint fd)
{
	if (ctrl_registry)
		xmms_ctrl_registry_publish(ctrl_registry, fd);
}

gboolean ctrlsocket_client_signal(const gchar *identity, gint signo)
{
	if (!ctrl_registry)
		return FALSE;
	xmms_ctrl_registry_reap(ctrl_registry);
	return xmms_ctrl_registry_signal(ctrl_registry, identity, signo);
}

gboolean ctrlsocket_client_inband(const gchar *identity)
{
	guint32 capabilities = 0;

	if (!ctrl_registry)
		return FALSE;
	xmms_ctrl_registry_reap(ctrl_registry);
	return xmms_ctrl_registry_capabilities(ctrl_registry, identity,
					       &capabilities) &&
	       (capabilities & XMMS_CTRL_CLIENT_CAP_INBAND) != 0;
}

gboolean ctrlsocket_client_present(const gchar *identity, const gchar *page)
{
	const gchar *target = page ? page : "";
	GByteArray *frame;
	gboolean sent;

	if (!ctrl_registry)
		return FALSE;
	xmms_ctrl_registry_reap(ctrl_registry);
	frame = client_event_frame(CMD_CLIENT_PRESENT, target,
				   (guint32) strlen(target) + 1);
	if (!frame)
		return FALSE;
	sent = xmms_ctrl_registry_send(ctrl_registry, identity,
				       XMMS_CTRL_CLIENT_CAP_INBAND, frame->data,
				       frame->len);
	g_byte_array_free(frame, TRUE);
	return sent;
}

static XmmsCtrlServeResult dispatch(PacketNode *pkt, GByteArray **reply)
{
	return xmms_ctrl_process_packet(ctrlsocket_backend(), ctrl_registry,
					pkt->fd, pkt->hdr.command, pkt->data,
					pkt->hdr.data_length, reply);
}

XmmsCtrlServeResult ctrlsocket_handle_registration(PacketNode *pkt,
						   GByteArray **reply)
{
	return dispatch(pkt, reply);
}

XmmsCtrlServeResult ctrlsocket_run_extended(PacketNode *pkt,
					    GByteArray **reply)
{
	return dispatch(pkt, reply);
}
