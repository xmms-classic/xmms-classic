/*  XMMS - Cross-platform multimedia player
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

static const guint8 frame_magic[4] = { 'X', 'M', '2', 'F' };

static guint16 get_le16(const guint8 *p)
{
	return (guint16) p[0] | ((guint16) p[1] << 8);
}

static guint32 get_le32(const guint8 *p)
{
	return (guint32) p[0] | ((guint32) p[1] << 8) |
		((guint32) p[2] << 16) | ((guint32) p[3] << 24);
}

static gboolean recv_exact_timeout(gint fd, void *buffer, gsize count,
				   gint timeout_ms)
{
	guint8 *out = buffer;
	gsize used = 0;
	gint64 deadline = timeout_ms < 0 ? -1 :
		g_get_monotonic_time() + (gint64) timeout_ms * 1000;

	while (used < count)
	{
		ssize_t got = recv(fd, out + used, count - used, MSG_DONTWAIT);
		struct pollfd pfd = { fd, POLLIN, 0 };
		gint wait_ms = -1;
		gint ready;

		if (got > 0)
		{
			used += (gsize) got;
			continue;
		}
		if (got == 0)
			return FALSE;
		if (errno == EINTR)
			continue;
		if (errno != EAGAIN && errno != EWOULDBLOCK)
			return FALSE;
		if (deadline >= 0)
		{
			gint64 left = deadline - g_get_monotonic_time();

			if (left <= 0)
				return FALSE;
			wait_ms = (gint) ((left + 999) / 1000);
		}
		ready = poll(&pfd, 1, wait_ms);
		if (ready < 0 && errno != EINTR)
			return FALSE;
		if (ready == 0)
			return FALSE;
	}
	return TRUE;
}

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
	if (!recv_exact_timeout(fd, first, sizeof (first), timeout_ms))
		return XMMS_CTRL_V2_HANDSHAKE_ERROR;
	if (memcmp(first, frame_magic, sizeof (frame_magic)) != 0)
	{
		memset(&v1_header, 0, sizeof (v1_header));
		v1_header.version = get_le16(first);
		if (!recv_exact_timeout(fd, header_bytes + 4,
					sizeof (ServerPktHeader) - 4,
					timeout_ms))
			return XMMS_CTRL_V2_HANDSHAKE_ERROR;
		v1_header.data_length = get_le32(header_bytes + 4);
		if (v1_header.version == XMMS_PROTOCOL_VERSION &&
		    v1_header.data_length == 0)
			return XMMS_CTRL_V2_HANDSHAKE_LEGACY;
		return XMMS_CTRL_V2_HANDSHAKE_ERROR;
	}
	memcpy(header_bytes, first, sizeof (first));
	if (!recv_exact_timeout(fd, header_bytes + 4,
				sizeof (header_bytes) - 4, timeout_ms))
		return XMMS_CTRL_V2_HANDSHAKE_ERROR;
	if (!xmms_ctrl_v2_header_decode(header_bytes, &header) ||
	    header.version != XMMS_CTRL_PROTOCOL_VERSION_V2 ||
	    header.type != XMMS_CTRL_V2_FRAME_REPLY ||
	    header.request_id != 0 || header.command != CMD_V2_HELLO ||
	    header.length != XMMS_CTRL_V2_HELLO_REPLY_SIZE)
		return XMMS_CTRL_V2_HANDSHAKE_ERROR;
	if (!recv_exact_timeout(fd, payload, sizeof (payload), timeout_ms))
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

gboolean xmms_ctrl_v2_send_ping(gint fd, guint32 request_id)
{
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2,
		XMMS_CTRL_V2_FRAME_REQUEST, 0, request_id, CMD_PING, 0
	};

	return xmms_ctrl_v2_send_frame(fd, &header, NULL, 0);
}

gboolean xmms_ctrl_v2_recv_reply_timeout(gint fd, guint32 request_id,
					 guint32 command, gpointer *data,
					 guint32 *length, gint timeout_ms)
{
	XmmsCtrlV2FrameHeader header;
	guint8 bytes[XMMS_CTRL_V2_HEADER_SIZE];
	gpointer payload = NULL;

	if (data)
		*data = NULL;
	if (length)
		*length = 0;
	if (!recv_exact_timeout(fd, bytes, sizeof (bytes), timeout_ms))
		return FALSE;
	if (!xmms_ctrl_v2_header_decode(bytes, &header) ||
	    header.version != XMMS_CTRL_PROTOCOL_VERSION_V2 ||
	    header.type != XMMS_CTRL_V2_FRAME_REPLY ||
	    header.request_id != request_id || header.command != command ||
	    header.length > XMMS_CTRL_V2_MAX_PAYLOAD)
		return FALSE;
	if (header.length > 0)
	{
		payload = g_try_malloc0(header.length);
		if (!payload)
			return FALSE;
		if (!recv_exact_timeout(fd, payload, header.length,
					timeout_ms))
		{
			g_free(payload);
			return FALSE;
		}
	}
	if (data)
		*data = payload;
	else
		g_free(payload);
	if (length)
		*length = header.length;
	return TRUE;
}
