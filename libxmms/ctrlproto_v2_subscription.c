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
