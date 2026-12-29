#ifndef VIS_FRAME_REQUEST_H
#define VIS_FRAME_REQUEST_H

#include <glib.h>

#include "libxmms/ctrlproto.h"

#define VIS_STREAM_MAX_CLIENTS 64

typedef struct VisStreamHub VisStreamHub;
typedef gboolean (*VisStreamSampleFunc)(gpointer user_data,
					const XmmsCtrlVisStreamRequest *request,
					XmmsCtrlVisStreamFrame *sample);

gboolean vis_frame_serve_request(gint time_ms,
				 const XmmsCtrlVisRequest *request,
				 XmmsCtrlVisFrame *frame);
gboolean vis_frame_serve_request_serial(
	gint time_ms, const XmmsCtrlVisRequest *request,
	XmmsCtrlVisFrame *frame, guint64 *serial);

VisStreamHub *vis_stream_hub_new(VisStreamSampleFunc sample,
				 gpointer user_data);
void vis_stream_hub_free(VisStreamHub *hub);
gboolean vis_stream_hub_subscribe(VisStreamHub *hub, gint fd,
				  guint32 request_id,
				  const XmmsCtrlVisStreamRequest *request,
				  gint64 now_us);
void vis_stream_hub_unsubscribe(VisStreamHub *hub, gint fd);
gint vis_stream_hub_tick(VisStreamHub *hub, gint64 now_us);
gint vis_stream_hub_wait_ms(VisStreamHub *hub, gint64 now_us);
gsize vis_stream_hub_pending_bytes(VisStreamHub *hub);

#endif
