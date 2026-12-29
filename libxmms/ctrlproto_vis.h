/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef XMMS_CTRLPROTO_VIS_H
#define XMMS_CTRLPROTO_VIS_H

#include <glib.h>

/* Visualization frames use the in-process VisPlugin data model. */
#define XMMS_CTRL_VIS_PCM_SAMPLES	512
#define XMMS_CTRL_VIS_FREQ_BINS		256
#define XMMS_CTRL_VIS_WANT_PCM		(1 << 0)
#define XMMS_CTRL_VIS_WANT_FREQ		(1 << 1)
#define XMMS_CTRL_VIS_FRAME_VALID	(1 << 0)
#define XMMS_CTRL_VIS_STREAM_REQUEST_SIZE 12
#define XMMS_CTRL_VIS_STREAM_FRAME_BASE_SIZE 3104
#define XMMS_CTRL_VIS_STREAM_TITLE_MAX	1024
#define XMMS_CTRL_VIS_STREAM_FLAG_TITLE	(1u << 0)
#define XMMS_CTRL_VIS_STREAM_DEFAULT_REFRESH_MS 50
#define XMMS_CTRL_VIS_STREAM_MIN_REFRESH_MS 10
#define XMMS_CTRL_VIS_STREAM_MAX_REFRESH_MS 1000

typedef struct
{
	guint16 wants;
	guint16 pcm_channels;
	guint16 freq_channels;
	/* Zero keeps the audio-only reply. Start at one to receive changes. */
	guint16 title_revision;
}
XmmsCtrlVisRequest;

typedef struct
{
	guint16 wants;
	guint16 pcm_channels;
	guint16 freq_channels;
	guint16 flags;
	gint16 pcm[2][XMMS_CTRL_VIS_PCM_SAMPLES];
	gint16 freq[2][XMMS_CTRL_VIS_FREQ_BINS];
}
XmmsCtrlVisFrame;

typedef struct
{
	XmmsCtrlVisFrame frame;
	guint16 title_revision;
	gchar title[1024];
}
XmmsCtrlVisTitleFrame;

typedef struct
{
	guint16 wants;
	guint16 pcm_channels;
	guint16 freq_channels;
	guint16 title_revision;
	guint16 refresh_ms;
	guint16 reserved;
}
XmmsCtrlVisStreamRequest;

typedef struct
{
	XmmsCtrlVisFrame frame;
	guint64 playback_id;
	guint64 serial;
	guint32 time_ms;
	guint16 title_revision;
	guint16 stream_flags;
	gchar title[XMMS_CTRL_VIS_STREAM_TITLE_MAX];
}
XmmsCtrlVisStreamFrame;

static inline gboolean xmms_ctrl_vis_stream_sample_is_stale(
	gboolean have_last, guint64 last_serial,
	guint64 last_playback_id, guint32 last_time_ms,
	const XmmsCtrlVisStreamFrame *sample)
{
	if (!have_last || !sample->serial)
		return FALSE;
	if (last_serial && sample->serial < last_serial)
		return TRUE;
	if (sample->serial == last_serial &&
	    sample->playback_id == last_playback_id &&
	    sample->time_ms < last_time_ms)
		return TRUE;
	return FALSE;
}

void xmms_ctrl_v2_vis_stream_request_encode(
	const XmmsCtrlVisStreamRequest *request,
	guint8 out[XMMS_CTRL_VIS_STREAM_REQUEST_SIZE]);
gboolean xmms_ctrl_v2_vis_stream_request_decode(
	const guint8 *in, gsize length, XmmsCtrlVisStreamRequest *request);
gboolean xmms_ctrl_v2_vis_stream_frame_encode(
	const XmmsCtrlVisStreamFrame *frame, GByteArray **out);
gboolean xmms_ctrl_v2_vis_stream_frame_decode(
	const guint8 *in, gsize length, XmmsCtrlVisStreamFrame *frame);

#endif
