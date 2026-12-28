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
static const guint8 hello_magic[4] = { 'X', 'M', '2', 'H' };

static guint16 get_le16(const guint8 *p)
{
	return (guint16) p[0] | ((guint16) p[1] << 8);
}

static guint32 get_le32(const guint8 *p)
{
	return (guint32) p[0] | ((guint32) p[1] << 8) |
		((guint32) p[2] << 16) | ((guint32) p[3] << 24);
}

static void put_le16(guint8 *p, guint16 value)
{
	p[0] = (guint8) (value & 0xff);
	p[1] = (guint8) ((value >> 8) & 0xff);
}

static void put_le32(guint8 *p, guint32 value)
{
	p[0] = (guint8) (value & 0xff);
	p[1] = (guint8) ((value >> 8) & 0xff);
	p[2] = (guint8) ((value >> 16) & 0xff);
	p[3] = (guint8) ((value >> 24) & 0xff);
}

void xmms_ctrl_v2_header_encode(const XmmsCtrlV2FrameHeader *header,
				guint8 out[XMMS_CTRL_V2_HEADER_SIZE])
{
	memcpy(out, frame_magic, sizeof (frame_magic));
	out[4] = header->version;
	out[5] = header->type;
	put_le16(out + 6, header->flags);
	put_le32(out + 8, header->request_id);
	put_le32(out + 12, header->command);
	put_le32(out + 16, header->length);
}

gboolean xmms_ctrl_v2_header_decode(const guint8 in[XMMS_CTRL_V2_HEADER_SIZE],
				    XmmsCtrlV2FrameHeader *header)
{
	if (memcmp(in, frame_magic, sizeof (frame_magic)) != 0)
		return FALSE;
	header->version = in[4];
	header->type = in[5];
	header->flags = get_le16(in + 6);
	header->request_id = get_le32(in + 8);
	header->command = get_le32(in + 12);
	header->length = get_le32(in + 16);
	return TRUE;
}

void xmms_ctrl_v2_hello_request_encode(const XmmsCtrlV2HelloRequest *request,
				       guint8 out[XMMS_CTRL_V2_HELLO_REQUEST_SIZE])
{
	put_le16(out, request->min_version);
	put_le16(out + 2, request->max_version);
	put_le32(out + 4, request->capabilities);
	put_le32(out + 8, request->reserved);
}

gboolean xmms_ctrl_v2_hello_request_decode(const guint8 *in, gsize length,
					   XmmsCtrlV2HelloRequest *request)
{
	if (!in || length != XMMS_CTRL_V2_HELLO_REQUEST_SIZE)
		return FALSE;
	request->min_version = get_le16(in);
	request->max_version = get_le16(in + 2);
	request->capabilities = get_le32(in + 4);
	request->reserved = get_le32(in + 8);
	return TRUE;
}

void xmms_ctrl_v2_hello_reply_encode(const XmmsCtrlV2HelloReply *reply,
				     guint8 out[XMMS_CTRL_V2_HELLO_REPLY_SIZE])
{
	put_le16(out, reply->version);
	put_le16(out + 2, reply->status);
	put_le32(out + 4, reply->capabilities);
	put_le32(out + 8, reply->max_payload);
	put_le32(out + 12, reply->reserved);
	memcpy(out + 16, reply->instance_id,
	       XMMS_CTRL_INSTANCE_ID_SIZE);
}

gboolean xmms_ctrl_v2_hello_reply_decode(const guint8 *in, gsize length,
					 XmmsCtrlV2HelloReply *reply)
{
	if (!in || length != XMMS_CTRL_V2_HELLO_REPLY_SIZE)
		return FALSE;
	reply->version = get_le16(in);
	reply->status = get_le16(in + 2);
	reply->capabilities = get_le32(in + 4);
	reply->max_payload = get_le32(in + 8);
	reply->reserved = get_le32(in + 12);
	memcpy(reply->instance_id, in + 16, XMMS_CTRL_INSTANCE_ID_SIZE);
	return TRUE;
}

void xmms_ctrl_v2_probe_encode(const XmmsCtrlV2HelloRequest *request,
			       guint8 out[XMMS_CTRL_V2_PROBE_SIZE])
{
	memcpy(out, hello_magic, sizeof (hello_magic));
	xmms_ctrl_v2_hello_request_encode(request, out + 4);
}

gboolean xmms_ctrl_v2_probe_is_hello(const void *data, guint32 length)
{
	return data && length == XMMS_CTRL_V2_PROBE_SIZE &&
	       memcmp(data, hello_magic, sizeof (hello_magic)) == 0;
}

gboolean xmms_ctrl_v2_probe_decode(const void *data, guint32 length,
				   XmmsCtrlV2HelloRequest *request)
{
	if (!xmms_ctrl_v2_probe_is_hello(data, length))
		return FALSE;
	return xmms_ctrl_v2_hello_request_decode(
		(const guint8 *) data + 4, length - 4, request);
}

gboolean xmms_ctrl_v2_negotiate(const XmmsCtrlV2HelloRequest *request,
				guint32 server_capabilities,
				const guint8 instance_id[XMMS_CTRL_INSTANCE_ID_SIZE],
				XmmsCtrlV2HelloReply *reply)
{
	gboolean supported;

	memset(reply, 0, sizeof (*reply));
	if (instance_id)
		memcpy(reply->instance_id, instance_id,
		       XMMS_CTRL_INSTANCE_ID_SIZE);
	supported = request->min_version <= request->max_version &&
		request->min_version <= XMMS_CTRL_V2_PROTOCOL_MAX &&
		request->max_version >= XMMS_CTRL_V2_PROTOCOL_MIN;
	if (!supported)
	{
		reply->status = XMMS_CTRL_V2_HELLO_UNSUPPORTED_VERSION;
		return FALSE;
	}
	reply->version = XMMS_CTRL_PROTOCOL_VERSION_V2;
	reply->status = XMMS_CTRL_V2_HELLO_OK;
	reply->capabilities = server_capabilities & request->capabilities;
	reply->max_payload = XMMS_CTRL_V2_MAX_PAYLOAD;
	return TRUE;
}

static gint hex_nibble(gchar c)
{
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

void xmms_ctrl_v2_generate_instance_id(guint8 instance_id[XMMS_CTRL_INSTANCE_ID_SIZE])
{
	gchar *uuid = g_uuid_string_random();
	gsize i;
	guint count = 0;
	gint high = 0;

	memset(instance_id, 0, XMMS_CTRL_INSTANCE_ID_SIZE);
	for (i = 0; uuid && uuid[i] && count < XMMS_CTRL_INSTANCE_ID_SIZE * 2;
	     i++)
	{
		gint nibble = hex_nibble(uuid[i]);

		if (nibble < 0)
			continue;
		if (count % 2 == 0)
			high = nibble;
		else
			instance_id[count / 2] =
				(guint8) ((high << 4) | nibble);
		count++;
	}
	g_free(uuid);
	while (count < XMMS_CTRL_INSTANCE_ID_SIZE * 2)
	{
		guint32 value = g_random_int();

		instance_id[count / 2] = (guint8) (value & 0xff);
		count += 2;
	}
}

gboolean xmms_ctrl_v2_frame_encode(const XmmsCtrlV2FrameHeader *header,
				   const void *payload, guint32 length,
				   GByteArray **frame)
{
	XmmsCtrlV2FrameHeader out_header;
	guint8 bytes[XMMS_CTRL_V2_HEADER_SIZE];

	if (frame)
		*frame = NULL;
	if (!frame || length > XMMS_CTRL_V2_MAX_PAYLOAD)
		return FALSE;
	out_header = *header;
	out_header.length = length;
	xmms_ctrl_v2_header_encode(&out_header, bytes);
	*frame = g_byte_array_new();
	g_byte_array_append(*frame, bytes, sizeof (bytes));
	if (payload && length > 0)
		g_byte_array_append(*frame, payload, length);
	return TRUE;
}

gboolean xmms_ctrl_v2_send_frame(gint fd, const XmmsCtrlV2FrameHeader *header,
				 const void *payload, guint32 length)
{
	GByteArray *frame = NULL;
	gboolean sent;

	if (!xmms_ctrl_v2_frame_encode(header, payload, length, &frame))
		return FALSE;
	sent = xmms_ctrl_write_all(fd, frame->data, frame->len) >= 0;
	g_byte_array_free(frame, TRUE);
	return sent;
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

XmmsCtrlReadResult xmms_ctrl_v2_reader_read(XmmsCtrlV2Reader *reader, gint fd,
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
		    reader->parsed.type != XMMS_CTRL_V2_FRAME_REQUEST ||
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

gboolean xmms_ctrl_v2_reader_has_partial(const XmmsCtrlV2Reader *reader)
{
	return reader && (reader->header_used > 0 || reader->payload_used > 0 ||
			  reader->header_ready);
}
