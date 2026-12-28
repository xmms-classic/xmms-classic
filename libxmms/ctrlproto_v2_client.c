/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *  Copyright (C) 1998-2004  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <errno.h>
#include <glib.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "ctrlproto.h"
#include "ctrlproto_v2_internal.h"

XmmsCtrlV2HandshakeResult xmms_ctrl_v2_handshake(gint fd, guint16 min_version,
						 guint16 max_version,
						 guint32 capabilities,
						 XmmsCtrlV2HelloReply *reply,
						 gint timeout_ms)
{
	XmmsCtrlV2HelloRequest request = {
		min_version, max_version, capabilities, 0
	};
	guint8 probe[XMMS_CTRL_V2_PROBE_SIZE];
	guint8 first[4];
	XmmsCtrlV2FrameHeader header;
	guint8 header_bytes[XMMS_CTRL_V2_HEADER_SIZE];
	guint8 payload[XMMS_CTRL_V2_HELLO_REPLY_SIZE];
	XmmsCtrlV2HelloReply decoded = { 0 };
	ServerPktHeader v1_header;

	if (reply)
		memset(reply, 0, sizeof (*reply));
	xmms_ctrl_v2_probe_encode(&request, probe);
	if (!xmms_ctrl_send_request(fd, CMD_PING, probe, sizeof (probe)))
		return XMMS_CTRL_V2_HANDSHAKE_ERROR;
	if (!xmms_ctrl_v2_recv_exact_timeout(fd, first, sizeof (first), timeout_ms))
		return XMMS_CTRL_V2_HANDSHAKE_ERROR;
	if (memcmp(first, XMMS_CTRL_V2_FRAME_MAGIC, XMMS_CTRL_V2_FRAME_MAGIC_SIZE) != 0)
	{
		memset(&v1_header, 0, sizeof (v1_header));
		v1_header.version = xmms_ctrl_v2_get_le16(first);
		if (!xmms_ctrl_v2_recv_exact_timeout(fd, header_bytes + 4,
					sizeof (ServerPktHeader) - 4,
					timeout_ms))
			return XMMS_CTRL_V2_HANDSHAKE_ERROR;
		v1_header.data_length = xmms_ctrl_v2_get_le32(header_bytes + 4);
		if (v1_header.version == XMMS_PROTOCOL_VERSION &&
		    v1_header.data_length == 0)
			return XMMS_CTRL_V2_HANDSHAKE_LEGACY;
		return XMMS_CTRL_V2_HANDSHAKE_ERROR;
	}
	memcpy(header_bytes, first, sizeof (first));
	if (!xmms_ctrl_v2_recv_exact_timeout(fd, header_bytes + 4,
				sizeof (header_bytes) - 4, timeout_ms))
		return XMMS_CTRL_V2_HANDSHAKE_ERROR;
	if (!xmms_ctrl_v2_header_decode(header_bytes, &header) ||
	    header.version != XMMS_CTRL_PROTOCOL_VERSION_V2 ||
	    header.type != XMMS_CTRL_V2_FRAME_REPLY ||
	    header.request_id != 0 || header.command != CMD_V2_HELLO ||
	    header.length != XMMS_CTRL_V2_HELLO_REPLY_SIZE)
		return XMMS_CTRL_V2_HANDSHAKE_ERROR;
	if (!xmms_ctrl_v2_recv_exact_timeout(fd, payload, sizeof (payload), timeout_ms))
		return XMMS_CTRL_V2_HANDSHAKE_ERROR;
	if (!xmms_ctrl_v2_hello_reply_decode(payload, sizeof (payload),
					     &decoded))
		return XMMS_CTRL_V2_HANDSHAKE_ERROR;
	if (reply)
		*reply = decoded;
	if (decoded.status == XMMS_CTRL_V2_HELLO_OK &&
	    decoded.version == XMMS_CTRL_PROTOCOL_VERSION_V2)
		return XMMS_CTRL_V2_HANDSHAKE_OK;
	if (decoded.status == XMMS_CTRL_V2_HELLO_UNSUPPORTED_VERSION)
		return XMMS_CTRL_V2_HANDSHAKE_UNSUPPORTED;
	return XMMS_CTRL_V2_HANDSHAKE_ERROR;
}

XmmsCtrlV2Outcome xmms_ctrl_v2_client_sync(XmmsCtrlV2Client *client,
					   gint timeout_ms)
{
	XmmsCtrlV2Reply reply = { { 0 }, NULL };
	XmmsCtrlV2Outcome outcome;

	outcome = xmms_ctrl_v2_client_request(client, CMD_SYNC, NULL, 0,
					      &reply, timeout_ms);
	g_free(reply.data);
	return outcome;
}

static XmmsCtrlV2Outcome query_gint(XmmsCtrlV2Client *client, guint32 command,
				    gint *value, gint timeout_ms)
{
	XmmsCtrlV2Reply reply = { { 0 }, NULL };
	XmmsCtrlV2Outcome outcome = xmms_ctrl_v2_client_request(
		client, command, NULL, 0, &reply, timeout_ms);

	if (outcome != XMMS_CTRL_V2_OUTCOME_OK ||
	    reply.header.length < sizeof (gint) || !reply.data)
	{
		g_free(reply.data);
		return outcome == XMMS_CTRL_V2_OUTCOME_OK ?
			XMMS_CTRL_V2_OUTCOME_UNKNOWN : outcome;
	}
	memcpy(value, reply.data, sizeof (*value));
	g_free(reply.data);
	return XMMS_CTRL_V2_OUTCOME_OK;
}

static XmmsCtrlV2Outcome reconciled_action(XmmsCtrlV2Client *client,
					   guint32 query_command,
					   guint32 action_command,
					   const void *payload,
					   guint32 length,
					   gboolean increase,
					   gboolean *applied,
					   gboolean *reconciled,
					   gint timeout_ms)
{
	gint before = 0;
	gint after = 0;
	XmmsCtrlV2Reply reply = { { 0 }, NULL };
	XmmsCtrlV2Outcome outcome;

	if (applied)
		*applied = FALSE;
	if (reconciled)
		*reconciled = FALSE;
	outcome = query_gint(client, query_command, &before, timeout_ms);
	if (outcome != XMMS_CTRL_V2_OUTCOME_OK)
		return outcome;
	outcome = xmms_ctrl_v2_client_request(client, action_command,
					      payload, length, &reply,
					      timeout_ms);
	g_free(reply.data);
	if (outcome == XMMS_CTRL_V2_OUTCOME_OK)
	{
		if (applied)
			*applied = TRUE;
		return outcome;
	}
	if (outcome != XMMS_CTRL_V2_OUTCOME_UNKNOWN)
		return outcome;
	if (xmms_ctrl_v2_client_sync(client, timeout_ms) !=
	    XMMS_CTRL_V2_OUTCOME_OK)
		return XMMS_CTRL_V2_OUTCOME_UNKNOWN;
	outcome = query_gint(client, query_command, &after, timeout_ms);
	if (outcome == XMMS_CTRL_V2_OUTCOME_OK)
	{
		if (reconciled)
			*reconciled = TRUE;
		if (applied)
			*applied = increase ? after > before : after != before;
	}
	return XMMS_CTRL_V2_OUTCOME_UNKNOWN;
}

XmmsCtrlV2Outcome xmms_ctrl_v2_client_next(XmmsCtrlV2Client *client,
					   gboolean *applied,
					   gboolean *reconciled,
					   gint timeout_ms)
{
	return reconciled_action(client, CMD_GET_PLAYLIST_POS,
				 CMD_PLAYLIST_NEXT, NULL, 0, FALSE,
				 applied, reconciled, timeout_ms);
}

XmmsCtrlV2Outcome xmms_ctrl_v2_client_add(XmmsCtrlV2Client *client,
					  const gchar *url,
					  gboolean *applied,
					  gboolean *reconciled,
					  gint timeout_ms)
{
	if (!url)
		url = "";
	return reconciled_action(client, CMD_GET_PLAYLIST_LENGTH,
				 CMD_PLAYLIST_ADD_URL_STRING, url,
				 (guint32) strlen(url) + 1, TRUE,
				 applied, reconciled, timeout_ms);
}
