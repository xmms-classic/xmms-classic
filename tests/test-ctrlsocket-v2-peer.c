#include "test-ctrlsocket-v2-support.h"

typedef struct
{
	gint listen_fd;
	GThread *thread;
	volatile gint stop;
	gint handled;
	gint probes;
}
FakeV1Server;

static gboolean fake_v1_handle(FakeV1Server *server)
{
	ClientPktHeader hdr;
	gpointer data = NULL;
	gint conn;
	gboolean ok;

	conn = accept(server->listen_fd, NULL, NULL);
	if (conn < 0)
		return FALSE;
	ok = xmms_ctrl_recv_request_timeout(conn, &hdr, &data, 2000);
	g_assert_true(ok);
	g_assert_cmpuint(hdr.version, ==, XMMS_PROTOCOL_VERSION);
	g_assert_cmpuint(hdr.command, ==, CMD_PING);
	if (server->handled == 0)
	{
		g_assert_true(xmms_ctrl_v2_probe_is_hello(data,
							 hdr.data_length));
		server->probes++;
	}
	else
		g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_true(xmms_ctrl_send_ack(conn));
	g_free(data);
	close(conn);
	server->handled++;
	return TRUE;
}

static gpointer fake_v1_main(gpointer data)
{
	FakeV1Server *server = data;

	while (!g_atomic_int_get(&server->stop) && server->handled < 2)
	{
		struct pollfd pfd = { server->listen_fd, POLLIN, 0 };
		gint ready = poll(&pfd, 1, 20);

		if (ready > 0 && fake_v1_handle(server))
			continue;
		if (ready < 0 && errno != EINTR)
			break;
	}
	return NULL;
}

static void run_v2_client_probes_v1_server(gboolean abstract_mode)
{
	FakeV1Server server;
	struct sockaddr_un address;
	XmmsCtrlV2HelloReply reply = { 0 };
	ServerPktHeader hdr;
	gpointer data = (gpointer) 0x1;
	gint session = v2_session();
	gint fd;

	memset(&server, 0, sizeof (server));
	v2_use_mode(abstract_mode);
	server.listen_fd = v2_listen(session, &address);
	server.thread = g_thread_new("fake-v1", fake_v1_main, &server);

	fd = v2_connect(session);
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 2, 2,
					       XMMS_CTRL_V2_CAP_PING,
					       &reply, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_LEGACY);
	close(fd);

	fd = v2_connect(session);
	g_assert_true(xmms_ctrl_send_request(fd, CMD_PING, NULL, 0));
	g_assert_true(xmms_ctrl_recv_reply(fd, &hdr, &data));
	g_assert_cmpuint(hdr.version, ==, XMMS_PROTOCOL_VERSION);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(data);
	close(fd);

	g_thread_join(server.thread);
	g_assert_cmpint(server.handled, ==, 2);
	g_assert_cmpint(server.probes, ==, 1);
	close(server.listen_fd);
	if (!abstract_mode)
		g_unlink(address.sun_path);
	v2_use_mode(FALSE);
}

static void run_limits_and_truncation(gboolean abstract_mode)
{
	XmmsCtrlV2HelloReply reply = { 0 };
	XmmsCtrlV2FrameHeader oversized = {
		XMMS_CTRL_PROTOCOL_VERSION_V2,
		XMMS_CTRL_V2_FRAME_REQUEST, 0, 7, CMD_PING,
		XMMS_CTRL_V2_MAX_PAYLOAD + 1
	};
	XmmsCtrlV2FrameHeader partial = {
		XMMS_CTRL_PROTOCOL_VERSION_V2,
		XMMS_CTRL_V2_FRAME_REQUEST, 0, 8, CMD_PING, 0
	};
	V2Server server;
	struct sockaddr_un address;
	guint8 header[XMMS_CTRL_V2_HEADER_SIZE];
	gint session = v2_session();
	gint fd;

	v2_server_start(&server, session, &address, abstract_mode);
	fd = v2_connect(session);
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 2, 2,
					       XMMS_CTRL_V2_CAP_PING,
					       &reply, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_OK);
	xmms_ctrl_v2_header_encode(&oversized, header);
	{
		ssize_t written = write(fd, header, sizeof (header));

		g_assert_cmpint(written, ==, (ssize_t) sizeof (header));
	}
	g_assert_true(v2_wait_for_close(fd, 2000));
	close(fd);

	fd = v2_connect(session);
	memset(&reply, 0, sizeof (reply));
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 2, 2,
					       XMMS_CTRL_V2_CAP_PING,
					       &reply, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_OK);
	xmms_ctrl_v2_header_encode(&partial, header);
	{
		ssize_t written = write(fd, header, 7);

		g_assert_cmpint(written, ==, 7);
	}
	shutdown(fd, SHUT_WR);
	g_assert_true(v2_wait_for_close(fd, 2000));
	close(fd);

	fd = v2_connect(session);
	memset(&reply, 0, sizeof (reply));
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 2, 2,
					       XMMS_CTRL_V2_CAP_PING,
					       &reply, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_OK);
	g_assert_true(xmms_ctrl_v2_send_ping(fd, 9));
	v2_expect_reply(fd, 9);
	close(fd);
	v2_server_stop(&server, &address, abstract_mode);
}

typedef struct
{
	gint session;
	gboolean ok;
}
ConcurrentPeer;

static void expect_reply_ok(XmmsCtrlV2Client *client, guint32 id,
			    guint32 command, gboolean int_payload)
{
	XmmsCtrlV2Reply reply = { { 0 }, NULL };

	g_assert_cmpint(xmms_ctrl_v2_client_wait_reply(
		client, id, command, &reply, 2000), ==,
		XMMS_CTRL_V2_OUTCOME_OK);
	if (int_payload)
	{
		g_assert_nonnull(reply.data);
		g_assert_cmpint(*(gint *) reply.data, ==, 0x09a3);
	}
	else
		g_assert_null(reply.data);
	g_free(reply.data);
}

static gpointer concurrent_peer_main(gpointer data)
{
	ConcurrentPeer *peer = data;
	XmmsCtrlV2HelloReply hello = { 0 };
	XmmsCtrlV2Client *client;
	gint fd = v2_connect(peer->session);
	guint32 version_id = 0;
	guint32 ping1 = 0;
	guint32 ping2 = 0;

	if (xmms_ctrl_v2_handshake(fd, 2, 2, XMMS_CTRL_V2_CAP_PING,
				   &hello, 2000) !=
	    XMMS_CTRL_V2_HANDSHAKE_OK)
	{
		close(fd);
		return NULL;
	}
	client = xmms_ctrl_v2_client_new(fd);
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_GET_VERSION, NULL, 0, &version_id));
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_PING, NULL, 0, &ping1));
	g_assert_true(xmms_ctrl_v2_client_send_request(
		client, CMD_PING, NULL, 0, &ping2));
	expect_reply_ok(client, version_id, CMD_GET_VERSION, TRUE);
	expect_reply_ok(client, ping1, CMD_PING, FALSE);
	expect_reply_ok(client, ping2, CMD_PING, FALSE);
	peer->ok = TRUE;
	xmms_ctrl_v2_client_free(client);
	return NULL;
}

static void run_concurrent_peers(gboolean abstract_mode)
{
	V2Server server;
	struct sockaddr_un address;
	ConcurrentPeer peers[2];
	GThread *threads[2];
	gint session = v2_session();
	guint i;

	v2_server_start(&server, session, &address, abstract_mode);
	for (i = 0; i < G_N_ELEMENTS(peers); i++)
	{
		peers[i].session = session;
		peers[i].ok = FALSE;
		threads[i] = g_thread_new("v2-peer",
					  concurrent_peer_main, &peers[i]);
	}
	for (i = 0; i < G_N_ELEMENTS(threads); i++)
	{
		g_thread_join(threads[i]);
		g_assert_true(peers[i].ok);
	}
	v2_server_stop(&server, &address, abstract_mode);
}

static void test_filesystem_v2_concurrent_peers(void)
{
	run_concurrent_peers(FALSE);
}

static void test_abstract_v2_concurrent_peers(void)
{
	run_concurrent_peers(TRUE);
}

static void test_filesystem_v2_client_probes_v1_server(void)
{
	run_v2_client_probes_v1_server(FALSE);
}

static void test_abstract_v2_client_probes_v1_server(void)
{
	run_v2_client_probes_v1_server(TRUE);
}

static void test_filesystem_v2_limits(void)
{
	run_limits_and_truncation(FALSE);
}

static void test_abstract_v2_limits(void)
{
	run_limits_and_truncation(TRUE);
}

void register_ctrlsocket_v2_peer_tests(void);
void register_ctrlsocket_v2_peer_tests(void)
{
	g_test_add_func("/ctrlsocket-address/filesystem-v2-client-probes-v1-server",
			test_filesystem_v2_client_probes_v1_server);
	g_test_add_func("/ctrlsocket-address/abstract-v2-client-probes-v1-server",
			test_abstract_v2_client_probes_v1_server);
	g_test_add_func("/ctrlsocket-address/filesystem-v2-limits",
			test_filesystem_v2_limits);
	g_test_add_func("/ctrlsocket-address/abstract-v2-limits",
			test_abstract_v2_limits);
	g_test_add_func("/ctrlsocket-address/filesystem-v2-concurrent-peers",
			test_filesystem_v2_concurrent_peers);
	g_test_add_func("/ctrlsocket-address/abstract-v2-concurrent-peers",
			test_abstract_v2_concurrent_peers);
}
