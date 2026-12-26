#ifndef CONTROL_REPLY_H
#define CONTROL_REPLY_H

#include <glib.h>
#include "control_outbox.h"
#include "controlsocket_internal.h"

void xmms_ctrl_packet_free(PacketNode *pkt);
void xmms_ctrl_packet_finish_ack(PacketNode *pkt, XmmsCtrlOutbox *outbox);
void xmms_ctrl_packet_finish_reply(PacketNode *pkt, XmmsCtrlOutbox *outbox, GByteArray *reply, gboolean then_ack, gboolean keep_open);
void xmms_ctrl_packet_finish_bytes(PacketNode *pkt, XmmsCtrlOutbox *outbox, const void *data, gsize length);
void xmms_ctrl_packet_finish_gint(PacketNode *pkt, XmmsCtrlOutbox *outbox, gint val);
void xmms_ctrl_packet_finish_gboolean(PacketNode *pkt, XmmsCtrlOutbox *outbox, gboolean val);
void xmms_ctrl_packet_finish_gfloat(PacketNode *pkt, XmmsCtrlOutbox *outbox, gfloat val);
void xmms_ctrl_packet_finish_string(PacketNode *pkt, XmmsCtrlOutbox *outbox, const gchar *string);

#endif
