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

#include <glib.h>
#include <errno.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include "ctrlproto.h"
#include "ctrlproto_client.h"

#ifdef HAVE_UNISTD_H
#include <unistd.h>
#endif

int xmms_ctrl_read_all(int fd, void *buf, size_t count)
{
	size_t left = count;
	int r;

	do {
		r = read(fd, buf, left);
		if (r < 0)
			return -1;
		left -= r;
		buf = (char *)buf + r;
	} while (left > 0 && r > 0);
	return count - left;
}

static int ctrl_write_all(int fd, const void *buf, size_t count,
			  gboolean tolerate_peer_close)
{
	size_t left = count;

	do {
		int written = write(fd, buf, left);

		if (written < 0)
		{
			gboolean peer_closed = errno == EPIPE || errno == ECONNRESET;

			/* Callers that can race a client cancellation opt in to
			   treating a closed peer as an expected disconnect; every
			   other write error, and every default caller, stays a
			   visible warning. */
			if (!(tolerate_peer_close && peer_closed))
				g_warning("xmms_ctrl_write_all(): Failed to "
					  "send data: %s", strerror(errno));
			return -1;
		}
		left -= written;
		buf = (const char *)buf + written;
	} while (left > 0);
	return count;
}

int xmms_ctrl_write_all(int fd, const void *buf, size_t count)
{
	return ctrl_write_all(fd, buf, count, FALSE);
}

int xmms_ctrl_write_all_tolerate_peer_close(int fd, const void *buf,
					    size_t count)
{
	return ctrl_write_all(fd, buf, count, TRUE);
}

static gboolean ctrl_write_frame(int fd, const void *header, size_t header_length,
				 const void *data, guint32 length,
				 gboolean tolerate_peer_close)
{
	if (ctrl_write_all(fd, header, header_length,
			   tolerate_peer_close) < 0)
		return FALSE;
	if (data && length > 0)
		return ctrl_write_all(fd, data, length,
				      tolerate_peer_close) >= 0;
	return TRUE;
}

guint32 xmms_ctrl_client_capabilities_parse(const gchar *tokens)
{
	guint32 capabilities = 0;
	gchar **parts;

	if (!tokens || !*tokens)
		return 0;
	parts = g_strsplit_set(tokens, ", ", -1);
	for (guint i = 0; parts && parts[i]; i++)
	{
		if (strcmp(parts[i], XMMS_CTRL_CLIENT_CAP_INBAND_TOKEN) == 0)
			capabilities |= XMMS_CTRL_CLIENT_CAP_INBAND;
	}
	g_strfreev(parts);
	return capabilities;
}

gboolean xmms_ctrl_send_request(int fd, guint16 command, const void *data, guint32 length)
{
	ClientPktHeader hdr;

	hdr.version = XMMS_PROTOCOL_VERSION;
	hdr.command = command;
	hdr.data_length = length;
	return ctrl_write_frame(fd, &hdr, sizeof (hdr), data, length, FALSE);
}

static void append_reply_header(GByteArray *buffer, guint32 length)
{
	ServerPktHeader hdr;

	memset(&hdr, 0, sizeof (hdr));
	hdr.version = XMMS_PROTOCOL_VERSION;
	hdr.data_length = length;
	g_byte_array_append(buffer, (const guint8 *) &hdr, sizeof (hdr));
}

void xmms_ctrl_append_reply(GByteArray *buffer, const void *data, guint32 length)
{
	append_reply_header(buffer, length);
	if (data && length > 0)
		g_byte_array_append(buffer, (const guint8 *) data, length);
}

gboolean xmms_ctrl_send_reply(int fd, const void *data, guint32 length)
{
	ServerPktHeader hdr;

	memset(&hdr, 0, sizeof (hdr));
	hdr.version = XMMS_PROTOCOL_VERSION;
	hdr.data_length = length;
	return ctrl_write_frame(fd, &hdr, sizeof (hdr), data, length, TRUE);
}

gboolean xmms_ctrl_send_ack(int fd)
{
	return xmms_ctrl_send_reply(fd, NULL, 0);
}

static gboolean ctrl_recv_header(int fd, void *header, size_t length)
{
	return xmms_ctrl_read_all(fd, header, length) == (int)length;
}

static gboolean ctrl_recv_payload(int fd, guint32 length, gpointer *data)
{
	*data = NULL;
	if (length == 0)
		return TRUE;
	*data = g_try_malloc0(length);
	if (!*data)
		return FALSE;
	if (xmms_ctrl_read_all(fd, *data, length) != (int)length)
	{
		g_free(*data);
		*data = NULL;
		return FALSE;
	}
	return TRUE;
}

void xmms_ctrl_request_reader_init(XmmsCtrlRequestReader *reader)
{
	memset(reader, 0, sizeof (*reader));
}

void xmms_ctrl_request_reader_clear(XmmsCtrlRequestReader *reader)
{
	if (!reader)
		return;
	g_free(reader->payload);
	memset(reader, 0, sizeof (*reader));
}

static XmmsCtrlReadResult reader_read_some(gint fd, gpointer buffer,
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

XmmsCtrlReadResult xmms_ctrl_request_reader_read(XmmsCtrlRequestReader *reader,
						 gint fd, ClientPktHeader *hdr,
						 gpointer *data)
{
	XmmsCtrlReadResult result;

	*data = NULL;
	if (!reader->header_ready)
	{
		gsize used = reader->header_used;

		result = reader_read_some(fd, reader->header,
					  sizeof (reader->header), &used);
		reader->header_used = (guint32) used;
		if (result != XMMS_CTRL_READ_COMPLETE)
		{
			if (result == XMMS_CTRL_READ_ERROR)
				xmms_ctrl_request_reader_clear(reader);
			return result;
		}
		memcpy(&reader->parsed, reader->header,
		       sizeof (reader->parsed));
		if (reader->parsed.data_length > XMMS_CTRL_MAX_PAYLOAD)
		{
			xmms_ctrl_request_reader_clear(reader);
			return XMMS_CTRL_READ_ERROR;
		}
		reader->header_ready = TRUE;
		if (reader->parsed.data_length > 0)
		{
			reader->payload = g_try_malloc0(reader->parsed.data_length);
			if (!reader->payload)
			{
				xmms_ctrl_request_reader_clear(reader);
				return XMMS_CTRL_READ_ERROR;
			}
		}
	}
	if (reader->parsed.data_length > 0)
	{
		/* payload_used is guint32; use a local gsize for bounds. */
		gsize used = reader->payload_used;

		result = reader_read_some(fd, reader->payload,
					  reader->parsed.data_length, &used);
		reader->payload_used = (guint32) used;
		if (result != XMMS_CTRL_READ_COMPLETE)
		{
			if (result == XMMS_CTRL_READ_ERROR)
				xmms_ctrl_request_reader_clear(reader);
			return result;
		}
	}
	*hdr = reader->parsed;
	*data = reader->payload;
	memset(reader, 0, sizeof (*reader));
	return XMMS_CTRL_READ_COMPLETE;
}

gboolean xmms_ctrl_recv_request_timeout(int fd, ClientPktHeader *hdr,
					gpointer *data, gint timeout_ms)
{
	XmmsCtrlRequestReader reader;
	gint64 deadline = timeout_ms < 0 ? -1 :
		g_get_monotonic_time() + (gint64) timeout_ms * 1000;
	gboolean received = FALSE;

	xmms_ctrl_request_reader_init(&reader);
	*data = NULL;
	for (;;)
	{
		XmmsCtrlReadResult result;
		struct pollfd pfd = { fd, POLLIN, 0 };
		gint wait_ms = -1;
		gint ready;

		result = xmms_ctrl_request_reader_read(&reader, fd, hdr, data);
		if (result == XMMS_CTRL_READ_COMPLETE)
		{
			received = TRUE;
			break;
		}
		if (result == XMMS_CTRL_READ_ERROR)
			break;
		if (deadline >= 0)
		{
			gint64 left = deadline - g_get_monotonic_time();

			if (left <= 0)
				break;
			wait_ms = (gint) ((left + 999) / 1000);
		}
		ready = poll(&pfd, 1, wait_ms);
		if (ready < 0)
		{
			if (errno == EINTR)
				continue;
			break;
		}
		if (ready == 0)
			break;
	}
	xmms_ctrl_request_reader_clear(&reader);
	if (!received)
		*data = NULL;
	return received;
}

gboolean xmms_ctrl_recv_request(int fd, ClientPktHeader *hdr, gpointer *data)
{
	return xmms_ctrl_recv_request_timeout(fd, hdr, data,
					      XMMS_CTRL_REQUEST_TIMEOUT_MS);
}

gboolean xmms_ctrl_recv_reply(int fd, ServerPktHeader *hdr, gpointer *data)
{
	*data = NULL;
	if (!ctrl_recv_header(fd, hdr, sizeof (*hdr)))
		return FALSE;
	return ctrl_recv_payload(fd, hdr->data_length, data);
}

void xmms_ctrl_recv_ack(int fd)
{
	ServerPktHeader hdr;
	gpointer data;

	if (xmms_ctrl_recv_reply(fd, &hdr, &data))
		g_free(data);
}
