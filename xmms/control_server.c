/*  XMMS - Cross-platform multimedia player
 *
 *  Control-socket commands for control clients. The command handler is
 *  display-server independent: the core supplies a backend, tests supply
 *  a fake over a socket pair.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <string.h>

#include "control_server.h"
#include "control_server_plugins.h"
#include "control_server_util.h"
#include "control_registry.h"
#include "libxmms/trace.h"

gboolean xmms_ctrl_server_handles(guint16 command)
{
	if (xmms_ctrl_event_command(command))
		return FALSE;
	if (command >= CMD_PLUGIN_LIST && command <= CMD_CLIENT_UNREGISTER)
		return TRUE;
	if (command >= CMD_PLUGIN_LIST_IDENTITIES &&
	    command <= CMD_OUTPUT_SELECT_IDENTITY)
		return TRUE;
	if (xmms_ctrl_batch_command(command))
		return TRUE;
	return xmms_ctrl_subscription_command(command);
}

gboolean xmms_ctrl_registration_command(guint16 command)
{
	return command == CMD_CLIENT_REGISTER ||
	       command == CMD_CLIENT_UNREGISTER;
}

static GByteArray *config_value_payload(gboolean found, const gchar *value)
{
	GByteArray *payload = g_byte_array_new();
	XmmsCtrlConfigReply reply = { found ? 1 : 0, 0 };

	g_byte_array_append(payload, (const guint8 *) &reply, sizeof (reply));
	if (found && value)
		g_byte_array_append(payload, (const guint8 *) value,
				    strlen(value) + 1);
	return payload;
}

static GByteArray *handle_config_get(const XmmsCtrlBackend *backend,
				     gconstpointer data, guint32 length)
{
	const gchar *section;
	const gchar *key;
	gchar *value = NULL;
	gboolean found = FALSE;
	guint32 offset = 0;
	GByteArray *reply;

	if (!backend || !backend->config_get)
		return config_value_payload(FALSE, NULL);
	section = xmms_ctrl_next_string(data, length, &offset);
	key = section ? xmms_ctrl_next_string(data, length, &offset) : NULL;
	if (!section || !key || offset != length)
		return config_value_payload(FALSE, NULL);
	found = backend->config_get(backend->user_data, section, key, &value) &&
		value != NULL;
	if (!found)
	{
		g_free(value);
		value = NULL;
	}
	reply = config_value_payload(found, value);
	g_free(value);
	return reply;
}


static GByteArray *config_snapshot_payload(guint32 count)
{
	GByteArray *payload = g_byte_array_new();
	guint8 header[XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE];

	xmms_ctrl_config_snapshot_header_encode(
		XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC, count, header);
	g_byte_array_append(payload, header, sizeof (header));
	return payload;
}

static gboolean validate_config_snapshot_request(gconstpointer data,
						guint32 length, guint32 *count)
{
	const guint8 *bytes = data;
	guint32 magic;
	guint32 offset = XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE;
	guint32 i;

	if (!data || length < offset ||
	    !xmms_ctrl_config_snapshot_header_decode(bytes, offset, &magic,
						     count))
		return FALSE;
	if (magic != XMMS_CTRL_CONFIG_SNAPSHOT_MAGIC ||
	    *count > XMMS_CTRL_MAX_PAYLOAD / 8)
		return FALSE;
	for (i = 0; i < *count; i++)
	{
		if (!xmms_ctrl_next_string(data, length, &offset) ||
		    !xmms_ctrl_next_string(data, length, &offset))
			return FALSE;
	}
	return offset == length;
}

static GByteArray *handle_config_snapshot(const XmmsCtrlBackend *backend,
					  gconstpointer data, guint32 length)
{
	GByteArray *payload;
	guint32 count = 0;
	guint32 offset = XMMS_CTRL_CONFIG_SNAPSHOT_HEADER_SIZE;
	guint32 i;

	if (!validate_config_snapshot_request(data, length, &count))
		return config_snapshot_payload(0);
	payload = config_snapshot_payload(count);
	for (i = 0; i < count; i++)
	{
		const gchar *section = xmms_ctrl_next_string(data, length, &offset);
		const gchar *key = xmms_ctrl_next_string(data, length, &offset);
		gchar *value = NULL;
		gboolean found = FALSE;
		XmmsCtrlConfigSnapshotEntry entry;
		guint8 encoded[XMMS_CTRL_CONFIG_SNAPSHOT_ENTRY_SIZE];

		if (backend && backend->config_get)
			found = backend->config_get(backend->user_data, section,
					    key, &value) && value != NULL;
		if (!found)
		{
			g_free(value);
			value = NULL;
		}
		entry.key_length = (guint32) strlen(key) + 1;
		entry.value_length = found ? (guint32) strlen(value) + 1 : 0;
		entry.found = found ? 1 : 0;
		entry.reserved = 0;
		xmms_ctrl_config_snapshot_entry_encode(&entry, encoded);
		g_byte_array_append(payload, encoded, sizeof (encoded));
		g_byte_array_append(payload, (const guint8 *) key,
				    entry.key_length);
		if (found)
			g_byte_array_append(payload, (const guint8 *) value,
					    entry.value_length);
		g_free(value);
	}
	return payload;
}

static GByteArray *handle_config_set(const XmmsCtrlBackend *backend,
				     gconstpointer data, guint32 length)
{
	const gchar *section;
	const gchar *key;
	const gchar *value;
	guint32 offset = 0;
	gboolean ok = FALSE;

	if (backend && backend->config_set)
	{
		section = xmms_ctrl_next_string(data, length, &offset);
		key = section ? xmms_ctrl_next_string(data, length, &offset) : NULL;
		value = key ? xmms_ctrl_next_string(data, length, &offset) : NULL;
		if (section && key && value && offset == length)
			ok = backend->config_set(backend->user_data, section,
						 key, value);
	}
	return xmms_ctrl_status_payload(ok);
}

static GByteArray *handle_vis_frame(const XmmsCtrlBackend *backend,
				    gconstpointer data, guint32 length)
{
	XmmsCtrlVisRequest request;
	XmmsCtrlVisTitleFrame reply = { 0 };
	GByteArray *payload = g_byte_array_new();

	if (!xmms_ctrl_read_fixed(data, length, &request, sizeof (request)))
	{
		g_byte_array_append(payload, (const guint8 *) &reply.frame,
				    sizeof (reply.frame));
		return payload;
	}
	reply.frame.wants = request.wants;
	reply.frame.pcm_channels = request.pcm_channels;
	reply.frame.freq_channels = request.freq_channels;
	if (backend && backend->vis_frame)
		backend->vis_frame(backend->user_data, &request, &reply.frame);
	if (request.title_revision && backend && backend->vis_title)
		reply.title_revision = backend->vis_title(request.title_revision,
							 reply.title, sizeof (reply.title));
	if (reply.title_revision && reply.title_revision != request.title_revision)
		g_byte_array_append(payload, (const guint8 *) &reply,
				    sizeof (reply));
	else
		g_byte_array_append(payload, (const guint8 *) &reply.frame,
				    sizeof (reply.frame));
	return payload;
}

static XmmsCtrlServeResult handle_subscribe(const XmmsCtrlBackend *backend,
					    gint fd, gconstpointer data,
					    guint32 length, GByteArray **reply)
{
	XmmsCtrlSubscribeRequest request;

	if (fd < 0 || !backend || !backend->subscribe || !reply ||
	    !xmms_ctrl_v2_subscribe_request_decode(data, length, &request) ||
	    !backend->subscribe(backend->user_data, fd, request.interests,
				reply))
		return XMMS_CTRL_SERVE_ERROR;
	return XMMS_CTRL_SERVE_KEEP_OPEN;
}

static XmmsCtrlServeResult handle_unsubscribe(const XmmsCtrlBackend *backend,
					      gint fd, gconstpointer data,
					      guint32 length)
{
	(void) data;
	if (fd < 0 || length != 0 || !backend || !backend->unsubscribe ||
	    !backend->unsubscribe(backend->user_data, fd))
		return XMMS_CTRL_SERVE_ERROR;
	return XMMS_CTRL_SERVE_KEEP_OPEN;
}

static XmmsCtrlServeResult handle_playback_snapshot(
	const XmmsCtrlBackend *backend, gconstpointer data, guint32 length,
	GByteArray **reply)
{
	(void) data;
	if (length != 0 || !backend || !backend->playback_snapshot || !reply ||
	    !backend->playback_snapshot(backend->user_data, reply))
		return XMMS_CTRL_SERVE_ERROR;
	return XMMS_CTRL_SERVE_KEEP_OPEN;
}

static XmmsCtrlServeResult handle_registration(XmmsCtrlRegistry *registry,
					       gint fd,
					       gconstpointer data,
					       guint32 length,
					       gboolean register_client,
					       GByteArray **reply)
{
	const gchar *identity;
	guint32 offset = 0;
	gboolean accepted = FALSE;

	identity = xmms_ctrl_next_string(data, length, &offset);
	if (identity && offset == length)
	{
		if (register_client)
			accepted = xmms_ctrl_registry_register(registry, fd, identity);
		else
			accepted = xmms_ctrl_registry_unregister(registry, fd, identity);
	}
	*reply = xmms_ctrl_status_payload(accepted);
	if (register_client && accepted)
		return XMMS_CTRL_SERVE_KEEP_OPEN;
	return XMMS_CTRL_SERVE_CLOSE;
}

XmmsCtrlServeResult xmms_ctrl_process_packet(const XmmsCtrlBackend *backend,
					     XmmsCtrlRegistry *registry,
					     gint fd, guint16 command,
					     gconstpointer data,
					     guint32 length,
					     GByteArray **reply)
{
	*reply = NULL;
	if (command == CMD_V2_HELLO || xmms_ctrl_event_command(command))
		return XMMS_CTRL_SERVE_ERROR;
	switch (command)
	{
	case CMD_PLUGIN_LIST:
		*reply = xmms_ctrl_handle_plugin_list(backend, data, length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_PLUGIN_LIST_IDENTITIES:
		*reply = xmms_ctrl_handle_plugin_list_identities(backend,
								 data,
								 length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_PLUGIN_SET_ENABLED:
		*reply = xmms_ctrl_handle_plugin_state(backend, data, length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_PLUGIN_SET_ENABLED_IDENTITY:
		*reply = xmms_ctrl_handle_plugin_identity_state(backend, data,
								length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_PLUGIN_CONFIGURE:
		*reply = xmms_ctrl_handle_plugin_ref(backend, data, length,
						     TRUE);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_PLUGIN_CONFIGURE_IDENTITY:
		*reply = xmms_ctrl_handle_plugin_identity_ref(backend, data,
							      length, TRUE);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_PLUGIN_ABOUT:
		*reply = xmms_ctrl_handle_plugin_ref(backend, data, length,
						     FALSE);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_PLUGIN_ABOUT_IDENTITY:
		*reply = xmms_ctrl_handle_plugin_identity_ref(backend, data,
							      length,
							      FALSE);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_OUTPUT_SELECT:
		*reply = xmms_ctrl_handle_output_select(backend, data, length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_OUTPUT_SELECT_IDENTITY:
		*reply = xmms_ctrl_handle_output_select_identity(backend, data,
								 length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_CONFIG_GET:
		*reply = handle_config_get(backend, data, length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_CONFIG_SET:
		*reply = handle_config_set(backend, data, length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_CONFIG_SNAPSHOT:
		*reply = handle_config_snapshot(backend, data, length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_PLUGIN_LIST_BATCH_IDENTITIES:
		*reply = xmms_ctrl_handle_plugin_list_batch_identities(
			backend, data, length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_VIS_FRAME:
		*reply = handle_vis_frame(backend, data, length);
		return XMMS_CTRL_SERVE_CLOSE;
	case CMD_CLIENT_REGISTER:
		return handle_registration(registry, fd, data, length, TRUE, reply);
	case CMD_CLIENT_UNREGISTER:
		return handle_registration(registry, fd, data, length, FALSE, reply);
	case CMD_SUBSCRIBE:
		return handle_subscribe(backend, fd, data, length, reply);
	case CMD_UNSUBSCRIBE:
		return handle_unsubscribe(backend, fd, data, length);
	case CMD_PLAYBACK_SNAPSHOT:
		return handle_playback_snapshot(backend, data, length, reply);
	default:
		return XMMS_CTRL_SERVE_ERROR;
	}
}

XmmsCtrlServeResult xmms_ctrl_handle_packet(const XmmsCtrlBackend *backend,
					    XmmsCtrlRegistry *registry,
					    gint fd, guint16 command,
					    gconstpointer data,
					    guint32 length)
{
	GByteArray *reply = NULL;
	XmmsCtrlServeResult result;

	result = xmms_ctrl_process_packet(backend, registry, fd, command, data,
					  length, &reply);
	if (reply)
	{
		gboolean sent = xmms_ctrl_send_reply(fd, reply->data, reply->len);

		g_byte_array_free(reply, TRUE);
		if (!sent && !xmms_ctrl_registration_command(command))
			result = XMMS_CTRL_SERVE_ERROR;
	}
	return result;
}

XmmsCtrlServeResult xmms_ctrl_serve_one_timeout(const XmmsCtrlBackend *backend,
						XmmsCtrlRegistry *registry,
						gint fd, gint timeout_ms)
{
	ClientPktHeader hdr;
	gpointer data = NULL;
	XmmsCtrlServeResult result;

	if (!xmms_ctrl_recv_request_timeout(fd, &hdr, &data, timeout_ms))
		return XMMS_CTRL_SERVE_ERROR;
	result = xmms_ctrl_handle_packet(backend, registry, fd, hdr.command,
					 data, hdr.data_length);
	g_free(data);
	return result;
}
