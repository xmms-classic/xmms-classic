#ifndef CONTROL_REACTOR_INTERNAL_H
#define CONTROL_REACTOR_INTERNAL_H

#include "control_reactor.h"

typedef struct
{
	gint fd;
	XmmsCtrlRequestReader reader;
	XmmsCtrlV2Reader v2_reader;
	gboolean v2;
	guint32 capabilities;
	gint64 deadline_us;
}
ReactorClient;

struct XmmsCtrlReactor
{
	GPtrArray *clients;
	XmmsCtrlOutbox *outbox;
	gint request_timeout_ms;
	guint8 instance_id[XMMS_CTRL_INSTANCE_ID_SIZE];
	XmmsCtrlV2RequestHandler v2_handler;
	gpointer v2_user_data;
	XmmsCtrlStreamActiveFunc stream_active;
	gpointer stream_active_data;
	XmmsCtrlClientClosedFunc client_closed;
	gpointer client_closed_data;
};

void xmms_ctrl_reactor_queue_v2_reply_flags(
	XmmsCtrlReactor *reactor, gint fd, guint16 flags, guint32 request_id,
	guint32 command, const void *payload, guint32 length,
	gboolean keep_open);
gboolean xmms_ctrl_reactor_handle_v2_probe(XmmsCtrlReactor *reactor,
					   ReactorClient *client,
					   const XmmsCtrlV2HelloRequest *request);

#endif
