#ifndef VIS_FRAME_POLL_H
#define VIS_FRAME_POLL_H

#include <glib.h>

#include "libxmms/ctrlproto.h"

typedef struct VisFrameStream VisFrameStream;

typedef enum
{
	VIS_FRAME_STREAM_NONE = 0,
	VIS_FRAME_STREAM_FRAME,
	VIS_FRAME_STREAM_LEGACY,
	VIS_FRAME_STREAM_UNSUPPORTED
}
VisFrameStreamEventKind;

typedef struct
{
	VisFrameStreamEventKind kind;
	gboolean reconnected;
	gboolean replaced;
	guint64 generation;
	guint64 playback_id;
	guint64 serial;
	guint32 time_ms;
	guint16 title_revision;
	gboolean has_title;
	gchar title[XMMS_CTRL_VIS_STREAM_TITLE_MAX];
	XmmsCtrlVisFrame frame;
}
VisFrameStreamEvent;

gboolean vis_frame_poll(gint session, guint16 wants, guint16 pcm_channels,
			guint16 freq_channels, XmmsCtrlVisFrame *frame);
gboolean vis_frame_poll_title(gint session, XmmsCtrlVisRequest *request,
			      XmmsCtrlVisFrame *frame, gchar **changed);
VisFrameStream *vis_frame_stream_new(gint session,
				     const XmmsCtrlVisRequest *request,
				     guint refresh_ms);
void vis_frame_stream_free(VisFrameStream *stream);
gboolean vis_frame_stream_next(VisFrameStream *stream,
			       VisFrameStreamEvent *event, gint timeout_ms);
gboolean vis_frame_stream_is_connected(const VisFrameStream *stream);

#endif
