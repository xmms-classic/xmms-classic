#ifndef CONTROL_DISPATCH_H
#define CONTROL_DISPATCH_H

#include "control_outbox.h"
#include "control_reply.h"
#include "control_server.h"
#include "controlsocket_internal.h"

typedef struct
{
	/* TRUE when the inline reply consumed the request. */
	gboolean (*reply_inline)(gint fd, const ClientPktHeader *hdr,
				gpointer data, XmmsCtrlOutbox *outbox);
	XmmsCtrlServeResult (*serve_extended)(PacketNode *pkt,
					      GByteArray **reply);
	XmmsCtrlServeResult (*run_extended)(PacketNode *pkt,
					    GByteArray **reply);
	gboolean (*run_packet)(PacketNode *pkt);
	void (*run_playlist)(PacketNode *pkt);
} CtrlDispatchOps;

void ctrl_dispatch_reset(void);

void ctrl_dispatch_handle(gint fd, const ClientPktHeader *hdr, gpointer data,
			  XmmsCtrlOutbox *outbox, gboolean running,
			  const CtrlDispatchOps *ops);

gboolean ctrl_dispatch_drain(XmmsCtrlOutbox *outbox,
			     const CtrlDispatchOps *ops);

#endif
