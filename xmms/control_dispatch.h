#ifndef CONTROL_DISPATCH_H
#define CONTROL_DISPATCH_H

#include "control_outbox.h"
#include "control_reply.h"
#include "control_server.h"
#include "controlsocket_internal.h"

#define XMMS_CTRL_DISPATCH_BUDGET_US (8 * G_TIME_SPAN_MILLISECOND)

typedef void (*CtrlDispatchQuitFunc)(gpointer user_data);

typedef struct
{
	/* TRUE when the inline reply consumed the request; caller frees pkt. */
	gboolean (*reply_inline)(PacketNode *pkt, XmmsCtrlOutbox *outbox);
	XmmsCtrlServeResult (*serve_extended)(PacketNode *pkt,
					      GByteArray **reply);
	XmmsCtrlServeResult (*run_extended)(PacketNode *pkt,
					    GByteArray **reply);
	gboolean (*run_packet)(PacketNode *pkt);
	void (*registration_replied)(gint fd);
} CtrlDispatchOps;

void ctrl_dispatch_reset(void);
extern gint xmms_ctrl_dispatch_quiesced;
static inline void ctrl_dispatch_quiesce(void)
{
	g_atomic_int_set(&xmms_ctrl_dispatch_quiesced, 1);
	ctrl_dispatch_reset();
}
static inline gboolean ctrl_dispatch_quiesced(void)
{
	return g_atomic_int_get(&xmms_ctrl_dispatch_quiesced);
}

void ctrl_dispatch_bind_owner(GMainContext *context, XmmsCtrlOutbox *outbox,
			      const CtrlDispatchOps *ops,
			      CtrlDispatchQuitFunc quit, gpointer quit_data);
void ctrl_dispatch_unbind_owner(void);

void ctrl_dispatch_handle(gint fd, const ClientPktHeader *hdr, gpointer data,
			  XmmsCtrlOutbox *outbox, gboolean running,
			  const CtrlDispatchOps *ops);
void ctrl_dispatch_handle_v2(gint fd, const XmmsCtrlV2FrameHeader *hdr,
			     gpointer data, XmmsCtrlOutbox *outbox,
			     gboolean running, const CtrlDispatchOps *ops);

gboolean ctrl_dispatch_drain(XmmsCtrlOutbox *outbox,
			     const CtrlDispatchOps *ops);
gboolean ctrl_dispatch_drain_step(XmmsCtrlOutbox *outbox,
				  const CtrlDispatchOps *ops,
				  gint64 budget_us, gboolean *more);

#endif
