#ifndef TEST_CTRLSERVER_SUBSCRIPTIONS_H
#define TEST_CTRLSERVER_SUBSCRIPTIONS_H

#include <errno.h>
#include <glib/gstdio.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "../libxmms/ctrlproto.h"
#include "../libxmms/xmmsctrl_internal.h"

static inline gint subscription_session(void)
{
	static gint serial;

	return 50000 + ((gint) getpid() % 1000) * 16 + (serial++ % 16);
}

static inline gint subscription_listen(gint session,
				       struct sockaddr_un *address)
{
	gsize length;
	gint fd;
	gint bound;
	gint listening;

	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("SNAP_INSTANCE_NAME");
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	g_assert_cmpint(fd, >=, 0);
	length = xmms_ctrl_socket_address(session, address);
	g_assert_cmpuint(length, >, 0);
	g_unlink(address->sun_path);
	bound = bind(fd, (struct sockaddr *) address, length);
	g_assert_cmpint(bound, ==, 0);
	listening = listen(fd, 8);
	g_assert_cmpint(listening, ==, 0);
	return fd;
}

static inline void subscription_snapshot_send(
	gint fd, guint32 request_id, guint32 command, guint64 revision,
	guint64 position_revision, guint64 playback_id, const gchar *title)
{
	XmmsCtrlPlaybackSnapshot snapshot = { 0 };
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_REPLY,
		0, request_id, command, XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE
	};
	guint8 payload[XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE];

	snapshot.revision = revision;
	snapshot.position_revision = position_revision;
	snapshot.playback_id = playback_id;
	snapshot.state = XMMS_CTRL_PLAYBACK_PLAYING;
	snapshot.playlist_length = 3;
	snapshot.time_ms = 100;
	g_strlcpy(snapshot.title, title ? title : "", sizeof (snapshot.title));
	xmms_ctrl_v2_playback_snapshot_encode(&snapshot, payload);
	g_assert_true(xmms_ctrl_v2_send_frame(fd, &header, payload,
					      sizeof (payload)));
}

static inline gboolean subscription_read_request(
	gint fd, XmmsCtrlV2Reader *reader, XmmsCtrlV2FrameHeader *header,
	gpointer *data)
{
	gint64 deadline = g_get_monotonic_time() + 2 * G_USEC_PER_SEC;

	for (;;)
	{
		struct pollfd pfd = { fd, POLLIN, 0 };
		gint64 left = deadline - g_get_monotonic_time();
		gint ready;
		XmmsCtrlReadResult result;

		if (left <= 0)
			return FALSE;
		ready = poll(&pfd, 1, (gint) ((left + 999) / 1000));
		if (ready < 0 && errno == EINTR)
			continue;
		if (ready <= 0)
			return FALSE;
		result = xmms_ctrl_v2_reader_read(reader, fd, header, data);
		if (result == XMMS_CTRL_READ_COMPLETE)
			return TRUE;
		if (result == XMMS_CTRL_READ_ERROR)
			return FALSE;
	}
}

static inline void subscription_server_handshake(
	gint fd, const guint8 instance_id[XMMS_CTRL_INSTANCE_ID_SIZE],
	guint32 capabilities)
{
	ClientPktHeader hdr;
	gpointer data = NULL;
	XmmsCtrlV2HelloRequest request;
	XmmsCtrlV2HelloReply reply;
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_REPLY,
		0, 0, CMD_V2_HELLO, XMMS_CTRL_V2_HELLO_REPLY_SIZE
	};
	guint8 payload[XMMS_CTRL_V2_HELLO_REPLY_SIZE];

	g_assert_true(xmms_ctrl_recv_request_timeout(fd, &hdr, &data, 2000));
	g_assert_cmpuint(hdr.command, ==, CMD_PING);
	g_assert_true(xmms_ctrl_v2_probe_decode(data, hdr.data_length,
						&request));
	g_assert_true(xmms_ctrl_v2_negotiate(&request, capabilities,
					     instance_id, &reply));
	xmms_ctrl_v2_hello_reply_encode(&reply, payload);
	g_assert_true(xmms_ctrl_v2_send_frame(fd, &header, payload,
					      sizeof (payload)));
	g_free(data);
}

static inline void subscription_server_shutdown_request(
	gint fd, XmmsCtrlV2Reader *reader)
{
	XmmsCtrlV2FrameHeader header;
	gpointer data = NULL;

	if (!subscription_read_request(fd, reader, &header, &data))
		return;
	g_free(data);
}

#endif
