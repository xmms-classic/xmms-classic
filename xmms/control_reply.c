#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <string.h>

#include "control_reply.h"

static void ctrl_append(GByteArray *reply, const void *data, gsize length)
{
	g_byte_array_append(reply, (const guint8 *) data, length);
}

void xmms_ctrl_packet_free(PacketNode *pkt)
{
	if (pkt->data)
		g_free(pkt->data);
	g_free(pkt);
}

void xmms_ctrl_packet_finish_ack(PacketNode *pkt, XmmsCtrlOutbox *outbox)
{
	xmms_ctrl_outbox_queue_ack(outbox, pkt->fd, FALSE);
	pkt->fd = -1;
	xmms_ctrl_packet_free(pkt);
}

void xmms_ctrl_packet_finish_reply(PacketNode *pkt, XmmsCtrlOutbox *outbox, GByteArray *reply, gboolean then_ack, gboolean keep_open)
{
	xmms_ctrl_outbox_queue_reply(outbox, pkt->fd, reply->data, reply->len, then_ack, keep_open);
	g_byte_array_free(reply, TRUE);
	pkt->fd = -1;
	xmms_ctrl_packet_free(pkt);
}

void xmms_ctrl_packet_finish_bytes(PacketNode *pkt, XmmsCtrlOutbox *outbox, const void *data, gsize length)
{
	GByteArray *reply = g_byte_array_new();

	if (data && length > 0)
		ctrl_append(reply, data, length);
	xmms_ctrl_packet_finish_reply(pkt, outbox, reply, TRUE, FALSE);
}

void xmms_ctrl_packet_finish_gint(PacketNode *pkt, XmmsCtrlOutbox *outbox, gint val)
{
	xmms_ctrl_packet_finish_bytes(pkt, outbox, &val, sizeof (val));
}

void xmms_ctrl_packet_finish_gboolean(PacketNode *pkt, XmmsCtrlOutbox *outbox, gboolean val)
{
	xmms_ctrl_packet_finish_bytes(pkt, outbox, &val, sizeof (val));
}

void xmms_ctrl_packet_finish_gfloat(PacketNode *pkt, XmmsCtrlOutbox *outbox, gfloat val)
{
	xmms_ctrl_packet_finish_bytes(pkt, outbox, &val, sizeof (val));
}

void xmms_ctrl_packet_finish_string(PacketNode *pkt, XmmsCtrlOutbox *outbox, const gchar *string)
{
	xmms_ctrl_packet_finish_bytes(pkt, outbox, string, string ? strlen(string) + 1 : 0);
}
