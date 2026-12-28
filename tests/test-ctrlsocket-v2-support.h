#ifndef TEST_CTRLSOCKET_V2_SUPPORT_H
#define TEST_CTRLSOCKET_V2_SUPPORT_H

#include <errno.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "../libxmms/ctrlproto.h"
#include "../libxmms/xmmsctrl.h"
#include "../libxmms/xmmsctrl_internal.h"
#include "../xmms/control_outbox.h"
#include "../xmms/control_reactor.h"

static inline void v2_use_mode(gboolean abstract_mode)
{
	if (abstract_mode)
	{
		g_setenv("XMMS_SOCKET_ABSTRACT", "1", TRUE);
		g_setenv("SNAP_INSTANCE_NAME", "xmms-classic", TRUE);
	}
	else
	{
		g_unsetenv("XMMS_SOCKET_ABSTRACT");
		g_unsetenv("SNAP_INSTANCE_NAME");
	}
}

static inline gint v2_session(void)
{
	static gint serial;

	return 40000 + ((gint) getpid() % 1000) * 16 + (serial++ % 16);
}

static inline gint v2_listen(gint session, struct sockaddr_un *address)
{
	gint fd;
	gint bound;
	gint listening;
	gsize length;

	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	g_assert_cmpint(fd, >=, 0);
	length = xmms_ctrl_socket_address(session, address);
	g_assert_cmpuint(length, >, 0);
	if (!xmms_ctrl_socket_is_abstract())
		g_unlink(address->sun_path);
	bound = bind(fd, (struct sockaddr *) address, length);
	g_assert_cmpint(bound, ==, 0);
	listening = listen(fd, 8);
	g_assert_cmpint(listening, ==, 0);
	return fd;
}

static inline gint v2_connect(gint session)
{
	gint fd = xmms_connect_to_session_timeout(session, 5000);

	g_assert_cmpint(fd, >=, 0);
	return fd;
}

static inline gboolean v2_wait_for_close(gint fd, gint timeout_ms)
{
	struct pollfd pfd = { fd, POLLIN | POLLHUP, 0 };
	gchar byte;

	for (;;)
	{
		gint ready = poll(&pfd, 1, timeout_ms);
		ssize_t got;
		gint saved_errno;

		if (ready < 0)
		{
			if (errno == EINTR)
				continue;
			return FALSE;
		}
		if (ready == 0)
			return FALSE;
		got = recv(fd, &byte, 1, MSG_DONTWAIT);
		saved_errno = errno;
		if (got == 0)
			return TRUE;
		if (got < 0 && saved_errno != EAGAIN &&
		    saved_errno != EWOULDBLOCK && saved_errno != EINTR)
			return TRUE;
		if (got > 0)
			return FALSE;
	}
}

typedef struct
{
	XmmsCtrlReactor *reactor;
	gint listen_fd;
	GThread *thread;
	volatile gint stop;
}
V2Server;

static inline void v2_server_handle(gint fd, const ClientPktHeader *hdr,
				    gpointer data, gpointer user_data)
{
	V2Server *server = user_data;
	XmmsCtrlOutbox *outbox =
		xmms_ctrl_reactor_outbox(server->reactor);

	if (hdr->command == CMD_PING)
	{
		g_free(data);
		xmms_ctrl_outbox_queue_ack(outbox, fd, FALSE);
		return;
	}
	g_free(data);
	close(fd);
}

static inline void v2_server_handle_v2(gint fd,
				       const XmmsCtrlV2FrameHeader *hdr,
				       gpointer data, gpointer user_data)
{
	V2Server *server = user_data;
	XmmsCtrlOutbox *outbox =
		xmms_ctrl_reactor_outbox(server->reactor);
	XmmsCtrlV2FrameHeader reply = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_REPLY,
		0, hdr->request_id, hdr->command, 0
	};
	GByteArray *frame = NULL;
	gint version = 0x09a3;

	if (hdr->command == CMD_GET_VERSION)
	{
		if (xmms_ctrl_v2_frame_encode(&reply, &version,
					      sizeof (version), &frame))
		{
			xmms_ctrl_outbox_queue_frame(outbox, fd,
						     frame->data, frame->len,
						     TRUE);
			g_byte_array_free(frame, TRUE);
		}
	}
	else
	{
		reply.flags = XMMS_CTRL_V2_FLAG_REJECTED;
		if (xmms_ctrl_v2_frame_encode(&reply, NULL, 0, &frame))
		{
			xmms_ctrl_outbox_queue_frame(outbox, fd,
						     frame->data, frame->len,
						     TRUE);
			g_byte_array_free(frame, TRUE);
		}
	}
	g_free(data);
}

static inline gpointer v2_server_main(gpointer data)
{
	V2Server *server = data;

	while (!g_atomic_int_get(&server->stop))
		xmms_ctrl_reactor_poll(server->reactor, server->listen_fd,
				       20, v2_server_handle, server);
	return NULL;
}

static inline void v2_server_start(V2Server *server, gint session,
				   struct sockaddr_un *address,
				   gboolean abstract_mode)
{
	memset(server, 0, sizeof (*server));
	v2_use_mode(abstract_mode);
	server->listen_fd = v2_listen(session, address);
	server->reactor = xmms_ctrl_reactor_new(500);
	xmms_ctrl_reactor_set_v2_handler(server->reactor,
					 v2_server_handle_v2, server);
	server->thread = g_thread_new("v2-server", v2_server_main,
				      server);
}

static inline void v2_server_stop(V2Server *server,
				  struct sockaddr_un *address,
				  gboolean abstract_mode)
{
	g_atomic_int_set(&server->stop, 1);
	g_thread_join(server->thread);
	close(server->listen_fd);
	if (!abstract_mode)
		g_unlink(address->sun_path);
	xmms_ctrl_reactor_free(server->reactor);
	server->reactor = NULL;
	v2_use_mode(FALSE);
}

static inline void v2_expect_reply(gint fd, guint32 request_id)
{
	gpointer data = (gpointer) 0x1;
	guint32 length = 99;

	g_assert_true(xmms_ctrl_v2_recv_reply_timeout(fd, request_id,
						      CMD_PING, &data,
						      &length, 2000));
	g_assert_null(data);
	g_assert_cmpuint(length, ==, 0);
}

#endif
