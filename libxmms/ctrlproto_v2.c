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

static const guint8 hello_magic[4] = { 'X', 'M', '2', 'H' };

void xmms_ctrl_v2_header_encode(const XmmsCtrlV2FrameHeader *header,
				guint8 out[XMMS_CTRL_V2_HEADER_SIZE])
{
	memcpy(out, XMMS_CTRL_V2_FRAME_MAGIC, XMMS_CTRL_V2_FRAME_MAGIC_SIZE);
	out[4] = header->version;
	out[5] = header->type;
	xmms_ctrl_v2_put_le16(out + 6, header->flags);
	xmms_ctrl_v2_put_le32(out + 8, header->request_id);
	xmms_ctrl_v2_put_le32(out + 12, header->command);
	xmms_ctrl_v2_put_le32(out + 16, header->length);
}

gboolean xmms_ctrl_v2_header_decode(const guint8 in[XMMS_CTRL_V2_HEADER_SIZE],
				    XmmsCtrlV2FrameHeader *header)
{
	if (memcmp(in, XMMS_CTRL_V2_FRAME_MAGIC, XMMS_CTRL_V2_FRAME_MAGIC_SIZE) != 0)
		return FALSE;
	header->version = in[4];
	header->type = in[5];
	header->flags = xmms_ctrl_v2_get_le16(in + 6);
	header->request_id = xmms_ctrl_v2_get_le32(in + 8);
	header->command = xmms_ctrl_v2_get_le32(in + 12);
	header->length = xmms_ctrl_v2_get_le32(in + 16);
	return TRUE;
}

void xmms_ctrl_v2_hello_request_encode(const XmmsCtrlV2HelloRequest *request,
				       guint8 out[XMMS_CTRL_V2_HELLO_REQUEST_SIZE])
{
	xmms_ctrl_v2_put_le16(out, request->min_version);
	xmms_ctrl_v2_put_le16(out + 2, request->max_version);
	xmms_ctrl_v2_put_le32(out + 4, request->capabilities);
	xmms_ctrl_v2_put_le32(out + 8, request->reserved);
}

gboolean xmms_ctrl_v2_hello_request_decode(const guint8 *in, gsize length,
					   XmmsCtrlV2HelloRequest *request)
{
	if (!in || length != XMMS_CTRL_V2_HELLO_REQUEST_SIZE)
		return FALSE;
	request->min_version = xmms_ctrl_v2_get_le16(in);
	request->max_version = xmms_ctrl_v2_get_le16(in + 2);
	request->capabilities = xmms_ctrl_v2_get_le32(in + 4);
	request->reserved = xmms_ctrl_v2_get_le32(in + 8);
	return TRUE;
}

void xmms_ctrl_v2_hello_reply_encode(const XmmsCtrlV2HelloReply *reply,
				     guint8 out[XMMS_CTRL_V2_HELLO_REPLY_SIZE])
{
	xmms_ctrl_v2_put_le16(out, reply->version);
	xmms_ctrl_v2_put_le16(out + 2, reply->status);
	xmms_ctrl_v2_put_le32(out + 4, reply->capabilities);
	xmms_ctrl_v2_put_le32(out + 8, reply->max_payload);
	xmms_ctrl_v2_put_le32(out + 12, reply->reserved);
	memcpy(out + 16, reply->instance_id,
	       XMMS_CTRL_INSTANCE_ID_SIZE);
}

gboolean xmms_ctrl_v2_hello_reply_decode(const guint8 *in, gsize length,
					 XmmsCtrlV2HelloReply *reply)
{
	if (!in || length != XMMS_CTRL_V2_HELLO_REPLY_SIZE)
		return FALSE;
	reply->version = xmms_ctrl_v2_get_le16(in);
	reply->status = xmms_ctrl_v2_get_le16(in + 2);
	reply->capabilities = xmms_ctrl_v2_get_le32(in + 4);
	reply->max_payload = xmms_ctrl_v2_get_le32(in + 8);
	reply->reserved = xmms_ctrl_v2_get_le32(in + 12);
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

gboolean xmms_ctrl_v2_recv_exact_timeout(gint fd, void *buffer, gsize count,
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
	if (!xmms_ctrl_v2_recv_exact_timeout(fd, bytes, sizeof (bytes), timeout_ms))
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
		if (!xmms_ctrl_v2_recv_exact_timeout(fd, payload, header.length,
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

void xmms_ctrl_v2_vis_stream_request_encode(
	const XmmsCtrlVisStreamRequest *request,
	guint8 out[XMMS_CTRL_VIS_STREAM_REQUEST_SIZE])
{
	xmms_ctrl_v2_put_le16(out, request->wants);
	xmms_ctrl_v2_put_le16(out + 2, request->pcm_channels);
	xmms_ctrl_v2_put_le16(out + 4, request->freq_channels);
	xmms_ctrl_v2_put_le16(out + 6, request->title_revision);
	xmms_ctrl_v2_put_le16(out + 8, request->refresh_ms);
	xmms_ctrl_v2_put_le16(out + 10, request->reserved);
}

gboolean xmms_ctrl_v2_vis_stream_request_decode(
	const guint8 *in, gsize length, XmmsCtrlVisStreamRequest *request)
{
	if (!in || !request || length != XMMS_CTRL_VIS_STREAM_REQUEST_SIZE)
		return FALSE;
	request->wants = xmms_ctrl_v2_get_le16(in);
	request->pcm_channels = xmms_ctrl_v2_get_le16(in + 2);
	request->freq_channels = xmms_ctrl_v2_get_le16(in + 4);
	request->title_revision = xmms_ctrl_v2_get_le16(in + 6);
	request->refresh_ms = xmms_ctrl_v2_get_le16(in + 8);
	request->reserved = xmms_ctrl_v2_get_le16(in + 10);
	return TRUE;
}

static void encode_vis_samples(const XmmsCtrlVisFrame *frame, guint8 *out)
{
	guint i;

	for (i = 0; i < 2; i++)
	{
		guint j;

		for (j = 0; j < XMMS_CTRL_VIS_PCM_SAMPLES; j++)
		{
			xmms_ctrl_v2_put_le16(out, (guint16) frame->pcm[i][j]);
			out += 2;
		}
	}
	for (i = 0; i < 2; i++)
	{
		guint j;

		for (j = 0; j < XMMS_CTRL_VIS_FREQ_BINS; j++)
		{
			xmms_ctrl_v2_put_le16(out, (guint16) frame->freq[i][j]);
			out += 2;
		}
	}
}

static void decode_vis_samples(const guint8 *in, XmmsCtrlVisFrame *frame)
{
	guint i;

	for (i = 0; i < 2; i++)
	{
		guint j;

		for (j = 0; j < XMMS_CTRL_VIS_PCM_SAMPLES; j++)
		{
			frame->pcm[i][j] = (gint16) xmms_ctrl_v2_get_le16(in);
			in += 2;
		}
	}
	for (i = 0; i < 2; i++)
	{
		guint j;

		for (j = 0; j < XMMS_CTRL_VIS_FREQ_BINS; j++)
		{
			frame->freq[i][j] = (gint16) xmms_ctrl_v2_get_le16(in);
			in += 2;
		}
	}
}

gboolean xmms_ctrl_v2_vis_stream_frame_encode(
	const XmmsCtrlVisStreamFrame *frame, GByteArray **out)
{
	guint8 header[32];
	guint8 samples[3072];
	guint16 stream_flags;
	gsize title_length = 0;

	if (out)
		*out = NULL;
	if (!frame || !out ||
	    (frame->stream_flags & ~XMMS_CTRL_VIS_STREAM_FLAG_TITLE) != 0)
		return FALSE;
	stream_flags = frame->stream_flags & XMMS_CTRL_VIS_STREAM_FLAG_TITLE;
	if (stream_flags & XMMS_CTRL_VIS_STREAM_FLAG_TITLE)
	{
		const gchar *end = memchr(frame->title, '\0',
					  XMMS_CTRL_VIS_STREAM_TITLE_MAX);

		if (!end)
			return FALSE;
		title_length = (gsize) (end - frame->title) + 1;
	}
	xmms_ctrl_v2_put_le64(header, frame->playback_id);
	xmms_ctrl_v2_put_le64(header + 8, frame->serial);
	xmms_ctrl_v2_put_le32(header + 16, frame->time_ms);
	xmms_ctrl_v2_put_le16(header + 20, frame->frame.wants);
	xmms_ctrl_v2_put_le16(header + 22, frame->frame.pcm_channels);
	xmms_ctrl_v2_put_le16(header + 24, frame->frame.freq_channels);
	xmms_ctrl_v2_put_le16(header + 26, frame->frame.flags);
	xmms_ctrl_v2_put_le16(header + 28, frame->title_revision);
	xmms_ctrl_v2_put_le16(header + 30, stream_flags);
	encode_vis_samples(&frame->frame, samples);
	*out = g_byte_array_new();
	g_byte_array_append(*out, header, sizeof (header));
	g_byte_array_append(*out, samples, sizeof (samples));
	if (title_length)
		g_byte_array_append(*out, (const guint8 *) frame->title,
				    title_length);
	return TRUE;
}

gboolean xmms_ctrl_v2_vis_stream_frame_decode(
	const guint8 *in, gsize length, XmmsCtrlVisStreamFrame *frame)
{
	if (!in || !frame ||
	    length < XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE)
		return FALSE;
	memset(frame, 0, sizeof (*frame));
	frame->playback_id = xmms_ctrl_v2_get_le64(in);
	frame->serial = xmms_ctrl_v2_get_le64(in + 8);
	frame->time_ms = xmms_ctrl_v2_get_le32(in + 16);
	frame->frame.wants = xmms_ctrl_v2_get_le16(in + 20);
	frame->frame.pcm_channels = xmms_ctrl_v2_get_le16(in + 22);
	frame->frame.freq_channels = xmms_ctrl_v2_get_le16(in + 24);
	frame->frame.flags = xmms_ctrl_v2_get_le16(in + 26);
	frame->title_revision = xmms_ctrl_v2_get_le16(in + 28);
	frame->stream_flags = xmms_ctrl_v2_get_le16(in + 30);
	if ((frame->stream_flags & ~XMMS_CTRL_VIS_STREAM_FLAG_TITLE) != 0)
		return FALSE;
	decode_vis_samples(in + 32, &frame->frame);
	if (frame->stream_flags & XMMS_CTRL_VIS_STREAM_FLAG_TITLE)
	{
		gsize title_length = length - XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE;

		if (title_length == 0 ||
		    title_length > XMMS_CTRL_VIS_STREAM_TITLE_MAX ||
		    in[length - 1] != '\0')
			return FALSE;
		memcpy(frame->title,
		       in + XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE, title_length);
	}
	else if (length != XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE)
		return FALSE;
	return TRUE;
}
