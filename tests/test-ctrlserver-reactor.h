#ifndef TEST_CTRLSERVER_REACTOR_H
#define TEST_CTRLSERVER_REACTOR_H

#include <errno.h>
#include <glib/gstdio.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include "test-ctrlserver-support.h"
#include "../xmms/control_reactor.h"
#include "../xmms/control_outbox.h"

typedef struct
{
	XmmsCtrlReactor *reactor;
	XmmsCtrlRegistry *registry;
	XmmsCtrlBackend backend;
	gint listen_fd;
	gint max_wait_ms;
	gint slow_sndbuf;
	volatile gint stop;
	volatile gint pings;
}
CtrlReaderThread;

static inline gint ctrl_test_listen(struct sockaddr_un *address)
{
	static gint serial;
	gchar *path;
	gint fd;

	memset(address, 0, sizeof (*address));
	address->sun_family = AF_UNIX;
	path = g_strdup_printf("%s/xmms-ctrl-test-%d-%d",
			       g_get_tmp_dir(), (gint) getpid(),
			       g_atomic_int_add(&serial, 1));
	g_strlcpy(address->sun_path, path, sizeof (address->sun_path));
	g_free(path);
	g_unlink(address->sun_path);
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	g_assert_cmpint(fd, >=, 0);
	{
		gint bound = bind(fd, (struct sockaddr *) address,
				  sizeof (*address));
		gint listening = listen(fd, 16);

		g_assert_cmpint(bound, ==, 0);
		g_assert_cmpint(listening, ==, 0);
	}
	return fd;
}

static inline gint ctrl_test_connect(const struct sockaddr_un *address)
{
	gint fd = socket(AF_UNIX, SOCK_STREAM, 0);
	gint connected;

	g_assert_cmpint(fd, >=, 0);
	connected = connect(fd, (const struct sockaddr *) address,
			    sizeof (*address));
	g_assert_cmpint(connected, ==, 0);
	return fd;
}

static inline void ctrl_test_set_recv_timeout(gint fd, gint timeout_ms)
{
	struct timeval tv = { timeout_ms / 1000, (timeout_ms % 1000) * 1000 };
	gint rc = setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof (tv));

	g_assert_cmpint(rc, ==, 0);
}

static inline gboolean ctrl_test_wait_for_peer_close(gint fd, gint timeout_ms)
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

static inline void ctrl_test_handle_request(gint fd, const ClientPktHeader *hdr,
					    gpointer data, gpointer user_data)
{
	CtrlReaderThread *state = user_data;
	XmmsCtrlOutbox *outbox =
		xmms_ctrl_reactor_outbox(state->reactor);
	gint command = hdr->command;

	if (command == CMD_PING)
	{
		g_free(data);
		g_atomic_int_inc(&state->pings);
		xmms_ctrl_outbox_queue_ack(outbox, fd, FALSE);
		return;
	}
	if (command == CMD_GET_VERSION)
	{
		gint version = 0x09a3;

		g_free(data);
		xmms_ctrl_outbox_queue_reply(outbox, fd, &version,
					     sizeof (version), TRUE, FALSE);
		return;
	}
	if (xmms_ctrl_server_handles(command))
	{
		XmmsCtrlServeResult result;
		GByteArray *reply = NULL;
		gboolean keep_open;

		if (state->slow_sndbuf > 0 && command == CMD_PLUGIN_LIST)
		{
			gint size = state->slow_sndbuf;

			setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &size,
				   sizeof (size));
		}
		result = xmms_ctrl_process_packet(&state->backend,
						  state->registry, fd, command,
						  data, hdr->data_length,
						  &reply);
		g_free(data);
		keep_open = result == XMMS_CTRL_SERVE_KEEP_OPEN;
		if (reply)
		{
			xmms_ctrl_outbox_queue_reply(outbox, fd, reply->data,
						     reply->len, FALSE,
						     keep_open);
			g_byte_array_free(reply, TRUE);
			if (command == CMD_CLIENT_REGISTER)
				xmms_ctrl_registry_publish(state->registry, fd);
		}
		else if (!keep_open)
			close(fd);
		return;
	}
	g_free(data);
	xmms_ctrl_outbox_queue_ack(outbox, fd, FALSE);
}

static inline gpointer ctrl_test_reader_main(gpointer data)
{
	CtrlReaderThread *state = data;

	while (!g_atomic_int_get(&state->stop))
		xmms_ctrl_reactor_poll(state->reactor, state->listen_fd,
				       state->max_wait_ms,
				       ctrl_test_handle_request, state);
	return NULL;
}

static inline GThread *ctrl_test_reader_start_with_timeout(CtrlReaderThread *state,
							   XmmsCtrlRegistry *registry,
							   XmmsCtrlBackend backend,
							   gint request_timeout_ms,
							   gint max_wait_ms,
							   gint slow_sndbuf,
							   gint64 flush_timeout_ms,
							   struct sockaddr_un *address)
{
	memset(state, 0, sizeof (*state));
	state->reactor = xmms_ctrl_reactor_new_with_timeout(request_timeout_ms,
							    flush_timeout_ms);
	state->registry = registry;
	state->backend = backend;
	state->max_wait_ms = max_wait_ms;
	state->slow_sndbuf = slow_sndbuf;
	state->listen_fd = ctrl_test_listen(address);
	return g_thread_new("ctrl-test-reader", ctrl_test_reader_main,
			    state);
}

static inline GThread *ctrl_test_reader_start(CtrlReaderThread *state,
					      XmmsCtrlRegistry *registry,
					      XmmsCtrlBackend backend,
					      gint request_timeout_ms,
					      gint max_wait_ms,
					      gint slow_sndbuf,
					      struct sockaddr_un *address)
{
	return ctrl_test_reader_start_with_timeout(state, registry, backend,
						   request_timeout_ms,
						   max_wait_ms, slow_sndbuf,
						   XMMS_CTRL_FLUSH_TIMEOUT_MS,
						   address);
}

static inline void ctrl_test_reader_stop(CtrlReaderThread *state,
					 struct sockaddr_un *address,
					 GThread *thread)
{
	g_atomic_int_set(&state->stop, 1);
	g_thread_join(thread);
	close(state->listen_fd);
	g_unlink(address->sun_path);
	xmms_ctrl_reactor_free(state->reactor);
	state->reactor = NULL;
}

#endif
