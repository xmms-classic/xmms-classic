/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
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

#include "ctrlproto.h"
#include "ctrlproto_v2_internal.h"

void xmms_ctrl_v2_subscribe_request_encode(const XmmsCtrlSubscribeRequest *request,
					   guint8 out[XMMS_CTRL_SUBSCRIBE_REQUEST_SIZE])
{
	xmms_ctrl_v2_put_le32(out, request->interests);
	xmms_ctrl_v2_put_le32(out + 4, request->reserved);
}

gboolean xmms_ctrl_v2_subscribe_request_decode(const guint8 *in, gsize length,
					       XmmsCtrlSubscribeRequest *request)
{
	if (!in || length != XMMS_CTRL_SUBSCRIBE_REQUEST_SIZE)
		return FALSE;
	request->interests = xmms_ctrl_v2_get_le32(in);
	request->reserved = xmms_ctrl_v2_get_le32(in + 4);
	return TRUE;
}

void xmms_ctrl_v2_playback_snapshot_encode(
	const XmmsCtrlPlaybackSnapshot *snapshot,
	guint8 out[XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE])
{
	memset(out, 0, XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE);
	xmms_ctrl_v2_put_le64(out, snapshot->revision);
	xmms_ctrl_v2_put_le64(out + 8, snapshot->position_revision);
	xmms_ctrl_v2_put_le64(out + 16, snapshot->playback_id);
	xmms_ctrl_v2_put_le32(out + 24, snapshot->playlist_pos);
	xmms_ctrl_v2_put_le32(out + 28, snapshot->playlist_length);
	xmms_ctrl_v2_put_le32(out + 32, snapshot->state);
	xmms_ctrl_v2_put_le32(out + 36, snapshot->time_ms);
	xmms_ctrl_v2_put_le32(out + 40, snapshot->flags);
	xmms_ctrl_v2_put_le32(out + 44, snapshot->volume_left);
	xmms_ctrl_v2_put_le32(out + 48, snapshot->volume_right);
	xmms_ctrl_v2_put_le32(out + 52, snapshot->reserved);
	g_strlcpy((gchar *) (out + 56), snapshot->title,
		  XMMS_CTRL_PLAYBACK_TITLE_MAX);
}

gboolean xmms_ctrl_v2_playback_snapshot_decode(
	const guint8 *in, gsize length,
	XmmsCtrlPlaybackSnapshot *snapshot)
{
	gboolean terminated = FALSE;
	gsize i;

	if (!in || length != XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE)
		return FALSE;
	memset(snapshot, 0, sizeof (*snapshot));
	snapshot->revision = xmms_ctrl_v2_get_le64(in);
	snapshot->position_revision = xmms_ctrl_v2_get_le64(in + 8);
	snapshot->playback_id = xmms_ctrl_v2_get_le64(in + 16);
	snapshot->playlist_pos = xmms_ctrl_v2_get_le32(in + 24);
	snapshot->playlist_length = xmms_ctrl_v2_get_le32(in + 28);
	snapshot->state = xmms_ctrl_v2_get_le32(in + 32);
	snapshot->time_ms = xmms_ctrl_v2_get_le32(in + 36);
	snapshot->flags = xmms_ctrl_v2_get_le32(in + 40);
	snapshot->volume_left = xmms_ctrl_v2_get_le32(in + 44);
	snapshot->volume_right = xmms_ctrl_v2_get_le32(in + 48);
	snapshot->reserved = xmms_ctrl_v2_get_le32(in + 52);
	for (i = 0; i < XMMS_CTRL_PLAYBACK_TITLE_MAX; i++)
	{
		snapshot->title[i] = (gchar) in[56 + i];
		if (snapshot->title[i] == '\0')
		{
			terminated = TRUE;
			break;
		}
	}
	return terminated;
}

void xmms_ctrl_v2_playback_position_encode(
	const XmmsCtrlPlaybackPosition *position,
	guint8 out[XMMS_CTRL_PLAYBACK_POSITION_SIZE])
{
	xmms_ctrl_v2_put_le64(out, position->revision);
	xmms_ctrl_v2_put_le64(out + 8, position->playback_id);
	xmms_ctrl_v2_put_le32(out + 16, position->time_ms);
	xmms_ctrl_v2_put_le32(out + 20, position->reserved);
}

gboolean xmms_ctrl_v2_playback_position_decode(
	const guint8 *in, gsize length,
	XmmsCtrlPlaybackPosition *position)
{
	if (!in || length != XMMS_CTRL_PLAYBACK_POSITION_SIZE)
		return FALSE;
	position->revision = xmms_ctrl_v2_get_le64(in);
	position->playback_id = xmms_ctrl_v2_get_le64(in + 8);
	position->time_ms = xmms_ctrl_v2_get_le32(in + 16);
	position->reserved = xmms_ctrl_v2_get_le32(in + 20);
	return TRUE;
}

void xmms_ctrl_v2_shutdown_event_encode(const XmmsCtrlShutdownEvent *event,
					guint8 out[XMMS_CTRL_SHUTDOWN_EVENT_SIZE])
{
	xmms_ctrl_v2_put_le32(out, event->reason);
	xmms_ctrl_v2_put_le32(out + 4, event->reserved);
}

gboolean xmms_ctrl_v2_shutdown_event_decode(const guint8 *in, gsize length,
					    XmmsCtrlShutdownEvent *event)
{
	if (!in || length != XMMS_CTRL_SHUTDOWN_EVENT_SIZE)
		return FALSE;
	event->reason = xmms_ctrl_v2_get_le32(in);
	event->reserved = xmms_ctrl_v2_get_le32(in + 4);
	return TRUE;
}

void xmms_ctrl_plugin_state_header_encode(
	guint32 magic, guint32 count, guint64 revision,
	guint8 out[XMMS_CTRL_PLUGIN_STATE_HEADER_SIZE])
{
	xmms_ctrl_v2_put_le32(out, magic);
	xmms_ctrl_v2_put_le32(out + 4, count);
	xmms_ctrl_v2_put_le64(out + 8, revision);
}

gboolean xmms_ctrl_plugin_state_header_decode(
	const guint8 *in, gsize length, guint32 *magic, guint32 *count,
	guint64 *revision)
{
	if (!in || length != XMMS_CTRL_PLUGIN_STATE_HEADER_SIZE)
		return FALSE;
	if (magic)
		*magic = xmms_ctrl_v2_get_le32(in);
	if (count)
		*count = xmms_ctrl_v2_get_le32(in + 4);
	if (revision)
		*revision = xmms_ctrl_v2_get_le64(in + 8);
	return TRUE;
}

void xmms_ctrl_plugin_state_entry_encode(
	const XmmsCtrlPluginStateEntry *entry,
	guint8 out[XMMS_CTRL_PLUGIN_STATE_ENTRY_SIZE])
{
	xmms_ctrl_v2_put_le16(out, entry->category);
	xmms_ctrl_v2_put_le16(out + 2, entry->flags);
	xmms_ctrl_v2_put_le16(out + 4, entry->identity_length);
	xmms_ctrl_v2_put_le16(out + 6, entry->reserved);
}

gboolean xmms_ctrl_plugin_state_entry_decode(
	const guint8 *in, gsize length,
	XmmsCtrlPluginStateEntry *entry)
{
	if (!in || !entry || length != XMMS_CTRL_PLUGIN_STATE_ENTRY_SIZE)
		return FALSE;
	entry->category = xmms_ctrl_v2_get_le16(in);
	entry->flags = xmms_ctrl_v2_get_le16(in + 2);
	entry->identity_length = xmms_ctrl_v2_get_le16(in + 4);
	entry->reserved = xmms_ctrl_v2_get_le16(in + 6);
	return TRUE;
}

static void plugin_state_item_free(gpointer data)
{
	XmmsCtrlPluginStateItem *item = data;

	if (!item)
		return;
	g_free(item->identity);
	g_free(item);
}

void xmms_ctrl_plugin_state_clear(XmmsCtrlPluginStateSnapshot *state)
{
	if (!state)
		return;
	if (state->items)
		g_ptr_array_unref(state->items);
	memset(state, 0, sizeof (*state));
}

void xmms_ctrl_plugin_state_items_init(XmmsCtrlPluginStateSnapshot *state)
{
	if (!state->items)
		state->items = g_ptr_array_new_with_free_func(
			plugin_state_item_free);
}

void xmms_ctrl_subscription_event_clear(XmmsCtrlSubscriptionEvent *event)
{
	if (!event)
		return;
	xmms_ctrl_plugin_state_clear(&event->plugin);
}

gboolean xmms_ctrl_v2_decode_plugin_state(
	const XmmsCtrlV2Reply *reply, XmmsCtrlPluginStateSnapshot *state)
{
	const guint8 *bytes = reply->data;
	guint32 magic;
	guint32 count;
	guint32 offset = XMMS_CTRL_PLUGIN_STATE_HEADER_SIZE;
	guint32 i;

	memset(state, 0, sizeof (*state));
	if (!bytes || reply->header.length < offset ||
	    !xmms_ctrl_plugin_state_header_decode(bytes, offset, &magic,
						  &count,
						  &state->revision) ||
	    magic != XMMS_CTRL_PLUGIN_STATE_MAGIC ||
	    count > XMMS_CTRL_MAX_PAYLOAD /
		    XMMS_CTRL_PLUGIN_STATE_ENTRY_SIZE)
		return FALSE;
	xmms_ctrl_plugin_state_items_init(state);
	for (i = 0; i < count; i++)
	{
		XmmsCtrlPluginStateEntry wire;
		XmmsCtrlPluginStateItem *item;

		if (reply->header.length - offset <
		    XMMS_CTRL_PLUGIN_STATE_ENTRY_SIZE ||
		    !xmms_ctrl_plugin_state_entry_decode(
			    bytes + offset,
			    XMMS_CTRL_PLUGIN_STATE_ENTRY_SIZE, &wire) ||
		    wire.reserved || wire.identity_length == 0)
			goto invalid;
		offset += XMMS_CTRL_PLUGIN_STATE_ENTRY_SIZE;
		if (reply->header.length - offset < wire.identity_length ||
		    bytes[offset + wire.identity_length - 1] != '\0')
			goto invalid;
		item = g_new0(XmmsCtrlPluginStateItem, 1);
		item->category = wire.category;
		item->flags = wire.flags;
		item->identity = g_strndup(
			(const gchar *) bytes + offset,
			wire.identity_length - 1);
		offset += wire.identity_length;
		g_ptr_array_add(state->items, item);
	}
	if (offset != reply->header.length)
		goto invalid;
	return TRUE;
invalid:
	xmms_ctrl_plugin_state_clear(state);
	return FALSE;
}

gboolean xmms_ctrl_v2_request_plugin_snapshot(
	XmmsCtrlV2Client *client, gint timeout_ms,
	XmmsCtrlPluginStateSnapshot *state)
{
	XmmsCtrlV2Reply reply = { { 0 }, NULL };
	XmmsCtrlV2Outcome outcome = xmms_ctrl_v2_client_request(
		client, CMD_PLUGIN_STATE_SNAPSHOT, NULL, 0, &reply,
		timeout_ms);
	gboolean decoded = outcome == XMMS_CTRL_V2_OUTCOME_OK &&
		xmms_ctrl_v2_decode_plugin_state(&reply, state);

	g_free(reply.data);
	return decoded;
}

gboolean xmms_ctrl_v2_plugin_event(
	XmmsCtrlV2Client *client, const XmmsCtrlV2Reply *reply,
	gint timeout_ms, guint64 *revision, gboolean *have_snapshot,
	XmmsCtrlPluginStateSnapshot *state, gboolean *resync)
{
	XmmsCtrlPluginStateSnapshot decoded;
	gboolean gap;

	if (!xmms_ctrl_v2_decode_plugin_state(reply, &decoded))
		return FALSE;
	if (*have_snapshot && decoded.revision <= *revision)
	{
		xmms_ctrl_plugin_state_clear(&decoded);
		return FALSE;
	}
	gap = !*have_snapshot || decoded.revision != *revision + 1;
	if (gap)
	{
		XmmsCtrlPluginStateSnapshot snapshot;

		xmms_ctrl_plugin_state_clear(&decoded);
		if (!xmms_ctrl_v2_request_plugin_snapshot(
			    client, timeout_ms, &snapshot))
			return FALSE;
		*revision = snapshot.revision;
		*have_snapshot = TRUE;
		*state = snapshot;
		*resync = TRUE;
		return TRUE;
	}
	*revision = decoded.revision;
	*have_snapshot = TRUE;
	*state = decoded;
	*resync = FALSE;
	return TRUE;
}
