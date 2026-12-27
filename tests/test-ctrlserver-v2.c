#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "test-ctrlserver-reactor.h"

static void expect_v2_ping_reply(gint fd, guint32 request_id)
{
	gpointer reply = (gpointer) 0x1;
	guint32 length = 99;

	g_assert_true(xmms_ctrl_v2_recv_reply_timeout(fd, request_id,
						      CMD_PING, &reply,
						      &length, 2000));
	g_assert_null(reply);
	g_assert_cmpuint(length, ==, 0);
}

static void test_v2_handshake_ping(void)
{
	XmmsCtrlBackend backend = { 0 };
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	CtrlReaderThread state;
	struct sockaddr_un address;
	XmmsCtrlV2HelloReply reply = { 0 };
	ServerPktHeader v1_hdr;
	gpointer v1_data = (gpointer) 0x1;
	guint8 instance[XMMS_CTRL_INSTANCE_ID_SIZE];
	GThread *thread;
	gint fd;
	gint v1_fd;

	thread = ctrl_test_reader_start(&state, registry, backend, 5000,
					20, 0, &address);
	fd = ctrl_test_connect(&address);
	ctrl_test_set_recv_timeout(fd, 2000);
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 2, 2,
					       XMMS_CTRL_V2_CAP_PING,
					       &reply, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_OK);
	xmms_ctrl_reactor_instance_id(state.reactor, instance);
	g_assert_cmpmem(reply.instance_id, XMMS_CTRL_INSTANCE_ID_SIZE,
			instance, XMMS_CTRL_INSTANCE_ID_SIZE);
	g_assert_cmpuint(reply.capabilities, ==, XMMS_CTRL_V2_CAP_PING);
	g_assert_cmpuint(reply.max_payload, ==,
			 XMMS_CTRL_V2_MAX_PAYLOAD);
	{
		gint pings = g_atomic_int_get(&state.pings);

		g_assert_cmpint(pings, ==, 0);
	}
	g_assert_true(xmms_ctrl_v2_send_ping(fd, 10));
	expect_v2_ping_reply(fd, 10);
	g_assert_true(xmms_ctrl_v2_send_ping(fd, 11));
	expect_v2_ping_reply(fd, 11);
	{
		gint pings = g_atomic_int_get(&state.pings);

		g_assert_cmpint(pings, ==, 0);
	}
	close(fd);

	v1_fd = ctrl_test_connect(&address);
	ctrl_test_set_recv_timeout(v1_fd, 2000);
	send_request(v1_fd, CMD_PING, NULL, 0);
	recv_reply(v1_fd, &v1_hdr, &v1_data);
	g_assert_cmpuint(v1_hdr.data_length, ==, 0);
	g_assert_null(v1_data);
	{
		gint pings = g_atomic_int_get(&state.pings);

		g_assert_cmpint(pings, ==, 1);
	}
	close(v1_fd);
	ctrl_test_reader_stop(&state, &address, thread);
	xmms_ctrl_registry_free(registry);
}

static void test_v2_rejects_unsupported_version(void)
{
	XmmsCtrlBackend backend = { 0 };
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	CtrlReaderThread state;
	struct sockaddr_un address;
	XmmsCtrlV2HelloReply bad = { 0 };
	XmmsCtrlV2HelloReply good = { 0 };
	GThread *thread;
	gint fd;

	thread = ctrl_test_reader_start(&state, registry, backend, 5000,
					20, 0, &address);
	fd = ctrl_test_connect(&address);
	ctrl_test_set_recv_timeout(fd, 2000);
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 3, 4,
					       XMMS_CTRL_V2_CAP_PING,
					       &bad, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_UNSUPPORTED);
	g_assert_cmpuint(bad.version, ==, 0);
	g_assert_cmpuint(bad.status, ==,
			 XMMS_CTRL_V2_HELLO_UNSUPPORTED_VERSION);
	g_assert_true(ctrl_test_wait_for_peer_close(fd, 2000));
	close(fd);

	fd = ctrl_test_connect(&address);
	ctrl_test_set_recv_timeout(fd, 2000);
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 2, 2,
					       XMMS_CTRL_V2_CAP_PING,
					       &good, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_OK);
	close(fd);
	ctrl_test_reader_stop(&state, &address, thread);
	xmms_ctrl_registry_free(registry);
}

static void test_v2_rejects_truncated_frame(void)
{
	XmmsCtrlBackend backend = { 0 };
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	CtrlReaderThread state;
	struct sockaddr_un address;
	XmmsCtrlV2HelloReply reply = { 0 };
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2,
		XMMS_CTRL_V2_FRAME_REQUEST, 0, 1, CMD_PING, 0
	};
	guint8 bytes[XMMS_CTRL_V2_HEADER_SIZE];
	GThread *thread;
	gint fd;

	thread = ctrl_test_reader_start_with_timeout(&state, registry,
						     backend, 100, 20, 0,
						     XMMS_CTRL_FLUSH_TIMEOUT_MS,
						     &address);
	fd = ctrl_test_connect(&address);
	ctrl_test_set_recv_timeout(fd, 2000);
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 2, 2,
					       XMMS_CTRL_V2_CAP_PING,
					       &reply, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_OK);
	xmms_ctrl_v2_header_encode(&header, bytes);
	{
		ssize_t written = write(fd, bytes, 7);

		g_assert_cmpint(written, ==, 7);
	}
	g_assert_true(ctrl_test_wait_for_peer_close(fd, 2000));
	close(fd);

	fd = ctrl_test_connect(&address);
	ctrl_test_set_recv_timeout(fd, 2000);
	memset(&reply, 0, sizeof (reply));
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 2, 2,
					       XMMS_CTRL_V2_CAP_PING,
					       &reply, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_OK);
	g_assert_true(xmms_ctrl_v2_send_ping(fd, 1));
	expect_v2_ping_reply(fd, 1);
	close(fd);
	ctrl_test_reader_stop(&state, &address, thread);
	xmms_ctrl_registry_free(registry);
}

static void test_v2_rejects_oversized_frame(void)
{
	XmmsCtrlBackend backend = { 0 };
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	CtrlReaderThread state;
	struct sockaddr_un address;
	XmmsCtrlV2HelloReply reply = { 0 };
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2,
		XMMS_CTRL_V2_FRAME_REQUEST, 0, 1, CMD_PING,
		XMMS_CTRL_V2_MAX_PAYLOAD + 1
	};
	guint8 bytes[XMMS_CTRL_V2_HEADER_SIZE];
	GThread *thread;
	gint fd;

	thread = ctrl_test_reader_start(&state, registry, backend, 5000,
					20, 0, &address);
	fd = ctrl_test_connect(&address);
	ctrl_test_set_recv_timeout(fd, 2000);
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 2, 2,
					       XMMS_CTRL_V2_CAP_PING,
					       &reply, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_OK);
	xmms_ctrl_v2_header_encode(&header, bytes);
	{
		ssize_t written = write(fd, bytes, sizeof (bytes));

		g_assert_cmpint(written, ==, (ssize_t) sizeof (bytes));
	}
	g_assert_true(ctrl_test_wait_for_peer_close(fd, 2000));
	close(fd);
	ctrl_test_reader_stop(&state, &address, thread);
	xmms_ctrl_registry_free(registry);
}

void register_ctrlserver_v2_tests(void);
void register_ctrlserver_v2_tests(void)
{
	g_test_add_func("/ctrlserver/v2-handshake-ping",
			test_v2_handshake_ping);
	g_test_add_func("/ctrlserver/v2-rejects-unsupported-version",
			test_v2_rejects_unsupported_version);
	g_test_add_func("/ctrlserver/v2-rejects-truncated-frame",
			test_v2_rejects_truncated_frame);
	g_test_add_func("/ctrlserver/v2-rejects-oversized-frame",
			test_v2_rejects_oversized_frame);
}
