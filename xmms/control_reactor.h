#ifndef CONTROL_REACTOR_H
#define CONTROL_REACTOR_H

#include <glib.h>
#include "libxmms/ctrlproto.h"
#include "control_outbox.h"

#define XMMS_CTRL_MAX_PENDING_CLIENTS 64

typedef struct XmmsCtrlReactor XmmsCtrlReactor;
typedef void (*XmmsCtrlRequestHandler)(gint fd, const ClientPktHeader *hdr,
				       gpointer data, gpointer user_data);
typedef void (*XmmsCtrlV2RequestHandler)(gint fd,
					 const XmmsCtrlV2FrameHeader *hdr,
					 gpointer data, gpointer user_data);
typedef void (*XmmsCtrlClientClosedFunc)(gint fd, gpointer user_data);
typedef gboolean (*XmmsCtrlStreamActiveFunc)(gint fd, gpointer user_data);

XmmsCtrlReactor *xmms_ctrl_reactor_new(gint request_timeout_ms);
XmmsCtrlReactor *xmms_ctrl_reactor_new_with_limits(gint request_timeout_ms,
						   gsize max_pending,
						   gsize max_total);
XmmsCtrlReactor *xmms_ctrl_reactor_new_with_timeout(gint request_timeout_ms,
						    gint64 flush_timeout_ms);
void xmms_ctrl_reactor_free(XmmsCtrlReactor *reactor);
XmmsCtrlOutbox *xmms_ctrl_reactor_outbox(XmmsCtrlReactor *reactor);
void xmms_ctrl_reactor_instance_id(const XmmsCtrlReactor *reactor,
				   guint8 instance_id[XMMS_CTRL_INSTANCE_ID_SIZE]);
void xmms_ctrl_reactor_set_v2_handler(XmmsCtrlReactor *reactor,
				      XmmsCtrlV2RequestHandler handler,
				      gpointer user_data);
void xmms_ctrl_reactor_set_stream_active(
	XmmsCtrlReactor *reactor, XmmsCtrlStreamActiveFunc callback,
	gpointer user_data);
void xmms_ctrl_reactor_set_client_closed(XmmsCtrlReactor *reactor,
					 XmmsCtrlClientClosedFunc callback,
					 gpointer user_data);
gint xmms_ctrl_reactor_pending(const XmmsCtrlReactor *reactor);
gboolean xmms_ctrl_reactor_flush(XmmsCtrlReactor *reactor, gint timeout_ms);
gint xmms_ctrl_reactor_poll(XmmsCtrlReactor *reactor, gint listen_fd,
			    gint max_wait_ms,
			    XmmsCtrlRequestHandler handler,
			    gpointer user_data);

#endif
