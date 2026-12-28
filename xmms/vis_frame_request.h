#ifndef VIS_FRAME_REQUEST_H
#define VIS_FRAME_REQUEST_H

#include <glib.h>

#include "libxmms/ctrlproto.h"

gboolean vis_frame_serve_request(gint time_ms,
				 const XmmsCtrlVisRequest *request,
				 XmmsCtrlVisFrame *frame);

#endif
