#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include "control_reactor_internal.h"

void xmms_ctrl_reactor_queue_v2_reply_flags(
	XmmsCtrlReactor *reactor, gint fd, guint16 flags, guint32 request_id,
	guint32 command, const void *payload, guint32 length,
	gboolean keep_open)
{
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_REPLY,
		flags, request_id, command, length
	};
	GByteArray *frame = NULL;

	if (!xmms_ctrl_v2_frame_encode(&header, payload, length, &frame))
		return;
	xmms_ctrl_outbox_queue_frame(reactor->outbox, fd, frame->data,
				     frame->len, keep_open);
	g_byte_array_free(frame, TRUE);
}

static void queue_v2_reply(XmmsCtrlReactor *reactor, gint fd,
			   guint32 request_id, guint32 command,
			   const void *payload, guint32 length,
			   gboolean keep_open)
{
	xmms_ctrl_reactor_queue_v2_reply_flags(reactor, fd, 0, request_id,
					       command, payload, length,
					       keep_open);
}

gboolean xmms_ctrl_reactor_handle_v2_probe(
	XmmsCtrlReactor *reactor, ReactorClient *client,
	const XmmsCtrlV2HelloRequest *request)
{
	XmmsCtrlV2HelloReply reply;
	guint8 payload[XMMS_CTRL_V2_HELLO_REPLY_SIZE];

	xmms_ctrl_v2_negotiate(request, XMMS_CTRL_V2_CAP_PING |
			       XMMS_CTRL_V2_CAP_PLUGIN_IDENTITIES |
			       XMMS_CTRL_V2_CAP_SUBSCRIPTIONS |
			       XMMS_CTRL_V2_CAP_VIS_STREAM |
			       XMMS_CTRL_V2_CAP_PLUGIN_STATE,
			       reactor->instance_id, &reply);
	xmms_ctrl_v2_hello_reply_encode(&reply, payload);
	if (reply.status == XMMS_CTRL_V2_HELLO_OK)
	{
		queue_v2_reply(reactor, client->fd, 0, CMD_V2_HELLO,
			       payload, sizeof (payload), TRUE);
		client->v2 = TRUE;
		client->capabilities = reply.capabilities;
		xmms_ctrl_v2_reader_init(&client->v2_reader);
		client->deadline_us = 0;
		return TRUE;
	}
	queue_v2_reply(reactor, client->fd, 0, CMD_V2_HELLO,
		       payload, sizeof (payload), FALSE);
	return FALSE;
}
