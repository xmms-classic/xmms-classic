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

#include <errno.h>
#include <glib.h>
#include <string.h>
#include <sys/socket.h>

#include "ctrlproto.h"
#include "ctrlproto_v2_internal.h"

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

static gboolean valid_frame_type(guint8 type, guint8 expected_type)
{
	if (expected_type == 0)
		return type >= XMMS_CTRL_V2_FRAME_REQUEST &&
		       type <= XMMS_CTRL_V2_FRAME_EVENT;
	return type == expected_type;
}

static XmmsCtrlReadResult reader_read(gint fd, XmmsCtrlV2Reader *reader,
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
		    !valid_frame_type(reader->parsed.type, expected_type) ||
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

XmmsCtrlReadResult xmms_ctrl_v2_reader_read_type(XmmsCtrlV2Reader *reader,
						 gint fd,
						 guint8 expected_type,
						 XmmsCtrlV2FrameHeader *hdr,
						 gpointer *data)
{
	return reader_read(fd, reader, expected_type, hdr, data);
}

XmmsCtrlReadResult xmms_ctrl_v2_reader_read(XmmsCtrlV2Reader *reader, gint fd,
					    XmmsCtrlV2FrameHeader *hdr,
					    gpointer *data)
{
	return reader_read(fd, reader, XMMS_CTRL_V2_FRAME_REQUEST, hdr,
			   data);
}

XmmsCtrlReadResult xmms_ctrl_v2_reader_read_any(XmmsCtrlV2Reader *reader,
						gint fd,
						XmmsCtrlV2FrameHeader *hdr,
						gpointer *data)
{
	return reader_read(fd, reader, 0, hdr, data);
}

gboolean xmms_ctrl_v2_reader_has_partial(const XmmsCtrlV2Reader *reader)
{
	return reader && (reader->header_used > 0 || reader->payload_used > 0 ||
			  reader->header_ready);
}
