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
#include "ctrlproto_v2_internal.h"

struct XmmsCtrlV2Client
{
	gint fd;
	gboolean open;
	guint32 next_id;
	XmmsCtrlV2Reader reader;
	GHashTable *replies;
};

static void stashed_reply_free(gpointer data)
{
	XmmsCtrlV2Reply *reply = data;

	if (!reply)
		return;
	g_free(reply->data);
	g_free(reply);
}

static gboolean client_send_all(gint fd, const guint8 *data, gsize length)
{
	gsize done = 0;

	while (done < length)
	{
		ssize_t sent = send(fd, data + done, length - done, MSG_NOSIGNAL);

		if (sent > 0)
		{
			done += (gsize) sent;
			continue;
		}
		if (sent < 0 && errno == EINTR)
			continue;
		return FALSE;
	}
	return TRUE;
}

static void client_mark_closed(XmmsCtrlV2Client *client)
{
	client->open = FALSE;
	if (client->fd >= 0)
	{
		close(client->fd);
		client->fd = -1;
	}
	xmms_ctrl_v2_reader_clear(&client->reader);
}

XmmsCtrlV2Client *xmms_ctrl_v2_client_new(gint fd)
{
	XmmsCtrlV2Client *client = g_new0(XmmsCtrlV2Client, 1);

	client->fd = fd;
	client->open = fd >= 0;
	client->next_id = 1;
	xmms_ctrl_v2_reader_init(&client->reader);
	client->replies = g_hash_table_new_full(g_direct_hash, g_direct_equal,
						NULL, stashed_reply_free);
	return client;
}

void xmms_ctrl_v2_client_free(XmmsCtrlV2Client *client)
{
	if (!client)
		return;
	if (client->fd >= 0)
		close(client->fd);
	xmms_ctrl_v2_reader_clear(&client->reader);
	g_hash_table_destroy(client->replies);
	g_free(client);
}

gboolean xmms_ctrl_v2_client_is_open(const XmmsCtrlV2Client *client)
{
	return client && client->open && client->fd >= 0;
}

gboolean xmms_ctrl_v2_client_send_request(XmmsCtrlV2Client *client,
					  guint32 command,
					  const void *payload,
					  guint32 length,
					  guint32 *request_id)
{
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_REQUEST,
		0, 0, command, length
	};
	GByteArray *frame = NULL;
	guint32 id;
	gboolean sent;

	if (request_id)
		*request_id = 0;
	if (!xmms_ctrl_v2_client_is_open(client))
		return FALSE;
	id = client->next_id++;
	if (client->next_id == 0)
		client->next_id = 1;
	if (id == 0)
		id = client->next_id++;
	header.request_id = id;
	if (!xmms_ctrl_v2_frame_encode(&header, payload, length, &frame))
		return FALSE;
	sent = client_send_all(client->fd, frame->data, frame->len);
	g_byte_array_free(frame, TRUE);
	if (!sent)
	{
		client_mark_closed(client);
		return FALSE;
	}
	if (request_id)
		*request_id = id;
	return TRUE;
}

static XmmsCtrlV2Outcome finish_reply(XmmsCtrlV2FrameHeader *header,
				      gpointer data, XmmsCtrlV2Reply *reply)
{
	XmmsCtrlV2Outcome outcome = (header->flags & XMMS_CTRL_V2_FLAG_REJECTED) ?
		XMMS_CTRL_V2_OUTCOME_REJECTED : XMMS_CTRL_V2_OUTCOME_OK;

	if (reply)
	{
		reply->header = *header;
		reply->data = data;
	}
	else
		g_free(data);
	return outcome;
}

static gboolean take_stashed_reply(XmmsCtrlV2Client *client, guint32 request_id,
				   XmmsCtrlV2FrameHeader *header,
				   gpointer *data)
{
	XmmsCtrlV2Reply *stashed;

	if (!g_hash_table_lookup_extended(client->replies,
					  GUINT_TO_POINTER(request_id),
					  NULL, (gpointer *) &stashed))
		return FALSE;
	g_hash_table_steal(client->replies, GUINT_TO_POINTER(request_id));
	*header = stashed->header;
	*data = stashed->data;
	stashed->data = NULL;
	stashed_reply_free(stashed);
	return TRUE;
}

XmmsCtrlV2Outcome xmms_ctrl_v2_client_wait_reply(XmmsCtrlV2Client *client,
						 guint32 request_id,
						 guint32 command,
						 XmmsCtrlV2Reply *reply,
						 gint timeout_ms)
{
	gint64 deadline = timeout_ms < 0 ? -1 :
		g_get_monotonic_time() + (gint64) timeout_ms * 1000;

	if (reply)
	{
		memset(&reply->header, 0, sizeof (reply->header));
		reply->data = NULL;
	}
	if (!client)
		return XMMS_CTRL_V2_OUTCOME_DISCONNECTED;
	for (;;)
	{
		XmmsCtrlV2FrameHeader header;
		gpointer data = NULL;

		if (take_stashed_reply(client, request_id, &header, &data))
		{
			if (header.command != command)
			{
				g_free(data);
				return XMMS_CTRL_V2_OUTCOME_UNKNOWN;
			}
			return finish_reply(&header, data,
					    reply);
		}
		if (!client->open || client->fd < 0)
			return XMMS_CTRL_V2_OUTCOME_UNKNOWN;
		{
			struct pollfd pfd = { client->fd, POLLIN, 0 };
			gint wait_ms = -1;
			gint ready;

			if (deadline >= 0)
			{
				gint64 left = deadline - g_get_monotonic_time();

				if (left <= 0)
					return XMMS_CTRL_V2_OUTCOME_UNKNOWN;
				wait_ms = (gint) ((left + 999) / 1000);
			}
			do
			{
				ready = poll(&pfd, 1, wait_ms);
			}
			while (ready < 0 && errno == EINTR);
			if (ready <= 0)
				return XMMS_CTRL_V2_OUTCOME_UNKNOWN;
			if (pfd.revents & POLLNVAL)
			{
				client_mark_closed(client);
				return XMMS_CTRL_V2_OUTCOME_UNKNOWN;
			}
		}
		{
			XmmsCtrlReadResult result = xmms_ctrl_v2_reader_read_type(
				&client->reader, client->fd,
				XMMS_CTRL_V2_FRAME_REPLY, &header, &data);

			if (result == XMMS_CTRL_READ_ERROR)
			{
				client_mark_closed(client);
				return XMMS_CTRL_V2_OUTCOME_UNKNOWN;
			}
			if (result == XMMS_CTRL_READ_INCOMPLETE)
				continue;
			if (header.request_id == request_id)
			{
				if (header.command != command)
				{
					g_free(data);
					return XMMS_CTRL_V2_OUTCOME_UNKNOWN;
				}
				return finish_reply(&header, data, reply);
			}
			{
				XmmsCtrlV2Reply *stashed = g_new0(XmmsCtrlV2Reply, 1);

				stashed->header = header;
				stashed->data = data;
				g_hash_table_replace(client->replies,
						     GUINT_TO_POINTER(header.request_id),
						     stashed);
			}
		}
	}
}

XmmsCtrlV2Outcome xmms_ctrl_v2_client_request(XmmsCtrlV2Client *client,
					      guint32 command,
					      const void *payload,
					      guint32 length,
					      XmmsCtrlV2Reply *reply,
					      gint timeout_ms)
{
	guint32 request_id;

	if (!xmms_ctrl_v2_client_send_request(client, command, payload,
					      length, &request_id))
		return XMMS_CTRL_V2_OUTCOME_DISCONNECTED;
	return xmms_ctrl_v2_client_wait_reply(client, request_id, command,
					      reply, timeout_ms);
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

void xmms_ctrl_v2_reader_init(XmmsCtrlV2Reader *reader)
{
	memset(reader, 0, sizeof (*reader));
}

void xmms_ctrl_v2_reader_clear(XmmsCtrlV2Reader *reader)
{
	if (!reader)
		return;
	g_free(reader->payload);
	memset(reader, 0, sizeof (*reader));
}

static XmmsCtrlReadResult v2_reader_read_some(gint fd, gpointer buffer,
					     gsize wanted, gsize *used)
{
	while (*used < wanted)
	{
		ssize_t got = recv(fd, (guint8 *) buffer + *used,
				   wanted - *used, MSG_DONTWAIT);

		if (got > 0)
		{
			*used += (gsize) got;
			continue;
		}
		if (got == 0)
			return XMMS_CTRL_READ_ERROR;
		if (errno == EINTR)
			continue;
		if (errno == EAGAIN || errno == EWOULDBLOCK)
			return XMMS_CTRL_READ_INCOMPLETE;
		return XMMS_CTRL_READ_ERROR;
	}
	return XMMS_CTRL_READ_COMPLETE;
}

XmmsCtrlReadResult xmms_ctrl_v2_reader_read_type(XmmsCtrlV2Reader *reader,
						 gint fd,
						 guint8 expected_type,
						 XmmsCtrlV2FrameHeader *hdr,
						 gpointer *data)
{
	XmmsCtrlReadResult result;

	*data = NULL;
	if (!reader->header_ready)
	{
		gsize used = reader->header_used;

		result = v2_reader_read_some(fd, reader->header,
					     sizeof (reader->header), &used);
		reader->header_used = (guint32) used;
		if (result != XMMS_CTRL_READ_COMPLETE)
		{
			if (result == XMMS_CTRL_READ_ERROR)
				xmms_ctrl_v2_reader_clear(reader);
			return result;
		}
		if (!xmms_ctrl_v2_header_decode(reader->header,
						&reader->parsed) ||
		    reader->parsed.version !=
				XMMS_CTRL_PROTOCOL_VERSION_V2 ||
		    reader->parsed.type != expected_type ||
		    reader->parsed.length > XMMS_CTRL_V2_MAX_PAYLOAD)
		{
			xmms_ctrl_v2_reader_clear(reader);
			return XMMS_CTRL_READ_ERROR;
		}
		reader->header_ready = TRUE;
		if (reader->parsed.length > 0)
		{
			reader->payload =
				g_try_malloc0(reader->parsed.length);
			if (!reader->payload)
			{
				xmms_ctrl_v2_reader_clear(reader);
				return XMMS_CTRL_READ_ERROR;
			}
		}
	}
	if (reader->parsed.length > 0)
	{
		gsize used = reader->payload_used;

		result = v2_reader_read_some(fd, reader->payload,
					     reader->parsed.length, &used);
		reader->payload_used = (guint32) used;
		if (result != XMMS_CTRL_READ_COMPLETE)
		{
			if (result == XMMS_CTRL_READ_ERROR)
				xmms_ctrl_v2_reader_clear(reader);
			return result;
		}
	}
	*hdr = reader->parsed;
	*data = reader->payload;
	memset(reader, 0, sizeof (*reader));
	return XMMS_CTRL_READ_COMPLETE;
}

XmmsCtrlReadResult xmms_ctrl_v2_reader_read(XmmsCtrlV2Reader *reader, gint fd,
					    XmmsCtrlV2FrameHeader *hdr,
					    gpointer *data)
{
	return xmms_ctrl_v2_reader_read_type(reader, fd,
					     XMMS_CTRL_V2_FRAME_REQUEST,
					     hdr, data);
}

gboolean xmms_ctrl_v2_reader_has_partial(const XmmsCtrlV2Reader *reader)
{
	return reader && (reader->header_used > 0 || reader->payload_used > 0 ||
			  reader->header_ready);
}
