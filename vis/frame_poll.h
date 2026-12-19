#ifndef VIS_FRAME_POLL_H
#define VIS_FRAME_POLL_H

#include <glib.h>

#include "libxmms/ctrlproto.h"

gboolean vis_frame_poll(gint session, guint16 wants, guint16 pcm_channels,
			guint16 freq_channels, XmmsCtrlVisFrame *frame);
gboolean vis_frame_poll_title(gint session, XmmsCtrlVisRequest *request,
			      XmmsCtrlVisFrame *frame, gchar **changed);

#endif
