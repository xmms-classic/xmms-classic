#include "test-ctrlsocket-v2-support.h"

static void run_handshake_ping(gboolean abstract_mode)
{
	XmmsCtrlV2HelloReply reply = { 0 };
	V2Server server;
	struct sockaddr_un address;
	guint8 instance[XMMS_CTRL_INSTANCE_ID_SIZE];
	gint session = v2_session();
	gint fd;

	v2_server_start(&server, session, &address, abstract_mode);
	fd = v2_connect(session);
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 2, 2,
					       XMMS_CTRL_V2_CAP_PING,
					       &reply, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_OK);
	g_assert_cmpuint(reply.version, ==, 2);
	g_assert_cmpuint(reply.status, ==, XMMS_CTRL_V2_HELLO_OK);
	g_assert_cmpuint(reply.capabilities, ==, XMMS_CTRL_V2_CAP_PING);
	g_assert_cmpuint(reply.max_payload, ==,
			 XMMS_CTRL_V2_MAX_PAYLOAD);
	xmms_ctrl_reactor_instance_id(server.reactor, instance);
	g_assert_cmpmem(reply.instance_id, XMMS_CTRL_INSTANCE_ID_SIZE,
			instance, XMMS_CTRL_INSTANCE_ID_SIZE);
	g_assert_true(xmms_ctrl_v2_send_ping(fd, 1));
	v2_expect_reply(fd, 1);
	g_assert_true(xmms_ctrl_v2_send_ping(fd, 2));
	v2_expect_reply(fd, 2);
	close(fd);
	v2_server_stop(&server, &address, abstract_mode);
}

static void run_identity_per_start(gboolean abstract_mode)
{
	XmmsCtrlV2HelloReply first = { 0 };
	XmmsCtrlV2HelloReply same = { 0 };
	XmmsCtrlV2HelloReply restarted = { 0 };
	V2Server server;
	struct sockaddr_un address;
	gint session = v2_session();
	gint fd;

	v2_server_start(&server, session, &address, abstract_mode);
	fd = v2_connect(session);
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 2, 2,
					       XMMS_CTRL_V2_CAP_PING,
					       &first, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_OK);
	close(fd);
	fd = v2_connect(session);
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 2, 2,
					       XMMS_CTRL_V2_CAP_PING,
					       &same, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_OK);
	close(fd);
	g_assert_cmpmem(first.instance_id, XMMS_CTRL_INSTANCE_ID_SIZE,
			same.instance_id, XMMS_CTRL_INSTANCE_ID_SIZE);
	v2_server_stop(&server, &address, abstract_mode);

	v2_server_start(&server, session, &address, abstract_mode);
	fd = v2_connect(session);
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 2, 2,
					       XMMS_CTRL_V2_CAP_PING,
					       &restarted, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_OK);
	close(fd);
	g_assert_true(memcmp(first.instance_id, restarted.instance_id,
			     XMMS_CTRL_INSTANCE_ID_SIZE) != 0);
	v2_server_stop(&server, &address, abstract_mode);
}

static void run_rejects_unsupported_version(gboolean abstract_mode)
{
	XmmsCtrlV2HelloReply reply = { 0 };
	XmmsCtrlV2HelloReply ok = { 0 };
	V2Server server;
	struct sockaddr_un address;
	gint session = v2_session();
	gint fd;

	v2_server_start(&server, session, &address, abstract_mode);
	fd = v2_connect(session);
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 3, 4,
					       XMMS_CTRL_V2_CAP_PING,
					       &reply, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_UNSUPPORTED);
	g_assert_cmpuint(reply.version, ==, 0);
	g_assert_cmpuint(reply.status, ==,
			 XMMS_CTRL_V2_HELLO_UNSUPPORTED_VERSION);
	close(fd);

	fd = v2_connect(session);
	g_assert_cmpint(xmms_ctrl_v2_handshake(fd, 2, 2,
					       XMMS_CTRL_V2_CAP_PING,
					       &ok, 2000), ==,
			XMMS_CTRL_V2_HANDSHAKE_OK);
	close(fd);
	v2_server_stop(&server, &address, abstract_mode);
}

static void run_v1_client_to_v2_server(gboolean abstract_mode)
{
	V2Server server;
	struct sockaddr_un address;
	ServerPktHeader hdr;
	gpointer data = (gpointer) 0x1;
	gint session = v2_session();
	gint fd;

	v2_server_start(&server, session, &address, abstract_mode);
	fd = v2_connect(session);
	g_assert_true(xmms_ctrl_send_request(fd, CMD_PING, NULL, 0));
	g_assert_true(xmms_ctrl_recv_reply(fd, &hdr, &data));
	g_assert_cmpuint(hdr.version, ==, XMMS_PROTOCOL_VERSION);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(data);
	close(fd);
	v2_server_stop(&server, &address, abstract_mode);
}

static void test_filesystem_v2_handshake_ping(void)
{
	run_handshake_ping(FALSE);
}

static void test_abstract_v2_handshake_ping(void)
{
	run_handshake_ping(TRUE);
}

static void test_filesystem_v2_identity_per_start(void)
{
	run_identity_per_start(FALSE);
}

static void test_abstract_v2_identity_per_start(void)
{
	run_identity_per_start(TRUE);
}

static void test_filesystem_v2_rejects_version(void)
{
	run_rejects_unsupported_version(FALSE);
}

static void test_abstract_v2_rejects_version(void)
{
	run_rejects_unsupported_version(TRUE);
}

static void test_filesystem_v1_client_v2_server(void)
{
	run_v1_client_to_v2_server(FALSE);
}

static void test_abstract_v1_client_v2_server(void)
{
	run_v1_client_to_v2_server(TRUE);
}

void register_ctrlsocket_v2_peer_tests(void);

void register_ctrlsocket_v2_tests(void);
void register_ctrlsocket_v2_tests(void)
{
	g_test_add_func("/ctrlsocket-address/filesystem-v2-handshake-ping",
			test_filesystem_v2_handshake_ping);
	g_test_add_func("/ctrlsocket-address/abstract-v2-handshake-ping",
			test_abstract_v2_handshake_ping);
	g_test_add_func("/ctrlsocket-address/filesystem-v2-identity-per-start",
			test_filesystem_v2_identity_per_start);
	g_test_add_func("/ctrlsocket-address/abstract-v2-identity-per-start",
			test_abstract_v2_identity_per_start);
	g_test_add_func("/ctrlsocket-address/filesystem-v2-rejects-version",
			test_filesystem_v2_rejects_version);
	g_test_add_func("/ctrlsocket-address/abstract-v2-rejects-version",
			test_abstract_v2_rejects_version);
	g_test_add_func("/ctrlsocket-address/filesystem-v1-client-v2-server",
			test_filesystem_v1_client_v2_server);
	g_test_add_func("/ctrlsocket-address/abstract-v1-client-v2-server",
			test_abstract_v1_client_v2_server);
	register_ctrlsocket_v2_peer_tests();
}
