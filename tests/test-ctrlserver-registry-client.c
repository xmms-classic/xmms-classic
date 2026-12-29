#include <poll.h>
#include <signal.h>
#include <string.h>
#include <fcntl.h>
#include "test-ctrlserver-support.h"
#include "test-ctrlserver-reactor.h"
#include "test-ctrlserver-dispatch.h"
#include "../xmms/control_registry.h"

static gboolean test_pair_quiet(int fd)
{
	struct pollfd pfd = { fd, POLLIN, 0 };
	gint ready = poll(&pfd, 1, 50);

	return ready == 0;
}

static void test_registration_capabilities_and_client_show(void)
{
	const gchar identity[] = "xmms-prefs";
	const gchar tokens[] = "inband";
	const gchar page[] = "vis";
	XmmsCtrlBackend backend = { 0 };
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	XmmsCtrlStatus status;
	XmmsCtrlV2Reader reader;
	XmmsCtrlV2FrameHeader frame;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gpointer frame_data = NULL;
	gchar registration[sizeof (identity) + sizeof (tokens)];
	gchar show[sizeof (identity) + sizeof (page)];
	guint32 capabilities = 0;
	int held[2], request[2];

	memcpy(registration, identity, sizeof (identity));
	memcpy(registration + sizeof (identity), tokens, sizeof (tokens));
	open_pair(held);
	send_request(held[0], CMD_CLIENT_REGISTER, registration,
		     sizeof (registration));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, held[1]), ==,
			XMMS_CTRL_SERVE_KEEP_OPEN);
	recv_reply(held[0], &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_free(reply);
	reply = NULL;
	g_assert_true(xmms_ctrl_registry_capabilities(registry, identity,
						       &capabilities));
	g_assert_cmpuint(capabilities, ==, XMMS_CTRL_CLIENT_CAP_INBAND);

	memcpy(show, identity, sizeof (identity));
	memcpy(show + sizeof (identity), page, sizeof (page));
	open_pair(request);
	send_request(request[0], CMD_CLIENT_SHOW, show, sizeof (show));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, request[1]),
			==, XMMS_CTRL_SERVE_CLOSE);
	recv_reply(request[0], &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_free(reply);
	close_pair(request);

	xmms_ctrl_v2_reader_init(&reader);
	{
		struct timeval timeout = { 1, 0 };

		setsockopt(held[0], SOL_SOCKET, SO_RCVTIMEO, &timeout,
			   sizeof (timeout));
	}
	g_assert_cmpint(xmms_ctrl_v2_reader_read_any(&reader, held[0], &frame,
						     &frame_data), ==,
			XMMS_CTRL_READ_COMPLETE);
	g_assert_cmpuint(frame.type, ==, XMMS_CTRL_V2_FRAME_EVENT);
	g_assert_cmpuint(frame.request_id, ==, 0);
	g_assert_cmpuint(frame.command, ==, CMD_CLIENT_PRESENT);
	g_assert_cmpstr(frame_data, ==, page);
	g_free(frame_data);
	xmms_ctrl_v2_reader_clear(&reader);

	close(held[0]);
	xmms_ctrl_registry_reap(registry);
	xmms_ctrl_registry_free(registry);
}

static void test_client_show_refuses_legacy_registration(void)
{
	const gchar identity[] = "xmms-prefs";
	const gchar page[] = "about";
	XmmsCtrlBackend backend = { 0 };
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	XmmsCtrlStatus status;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gchar show[sizeof (identity) + sizeof (page)];
	int held[2], request[2];

	open_pair(held);
	send_request(held[0], CMD_CLIENT_REGISTER, identity,
		     sizeof (identity));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, held[1]), ==,
			XMMS_CTRL_SERVE_KEEP_OPEN);
	recv_reply(held[0], &hdr, &reply);
	g_free(reply);
	reply = NULL;

	memcpy(show, identity, sizeof (identity));
	memcpy(show + sizeof (identity), page, sizeof (page));
	open_pair(request);
	send_request(request[0], CMD_CLIENT_SHOW, show, sizeof (show));
	g_assert_cmpint(xmms_ctrl_serve_one(&backend, registry, request[1]),
			==, XMMS_CTRL_SERVE_CLOSE);
	recv_reply(request[0], &hdr, &reply);
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 0);
	g_free(reply);
	close_pair(request);

	g_assert_true(test_pair_quiet(held[0]));
	close(held[0]);
	xmms_ctrl_registry_reap(registry);
	xmms_ctrl_registry_free(registry);
}

static void test_shutdown_broadcast_targets_inband_clients(void)
{
	const gchar legacy[] = "legacy-client";
	const gchar identity[] = "xmms-prefs";
	const gchar tokens[] = "inband";
	XmmsCtrlRegistry *registry = xmms_ctrl_registry_new();
	XmmsCtrlShutdownEvent event = { XMMS_CTRL_SHUTDOWN_INTENTIONAL, 0 };
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_EVENT,
		0, 0, CMD_SHUTDOWN_EVENT, XMMS_CTRL_SHUTDOWN_EVENT_SIZE
	};
	XmmsCtrlV2Reader reader;
	gpointer frame_data = NULL;
	guint8 payload[XMMS_CTRL_SHUTDOWN_EVENT_SIZE];
	GByteArray *frame = NULL;
	gchar registration[sizeof (identity) + sizeof (tokens)];
	int legacy_pair[2], inband_pair[2];

	xmms_ctrl_v2_shutdown_event_encode(&event, payload);
	g_assert_true(xmms_ctrl_v2_frame_encode(&header, payload,
						sizeof (payload), &frame));
	open_pair(legacy_pair);
	g_assert_true(xmms_ctrl_registry_register(registry, legacy_pair[1],
						  legacy));
	open_pair(inband_pair);
	memcpy(registration, identity, sizeof (identity));
	memcpy(registration + sizeof (identity), tokens, sizeof (tokens));
	g_assert_true(xmms_ctrl_registry_register_capabilities(
		registry, inband_pair[1], identity,
		xmms_ctrl_client_capabilities_parse(tokens)));
	g_assert_cmpuint(xmms_ctrl_registry_broadcast(
				 registry, XMMS_CTRL_CLIENT_CAP_INBAND,
				 frame->data, frame->len), ==, 1);

	xmms_ctrl_v2_reader_init(&reader);
	{
		struct timeval timeout = { 1, 0 };

		setsockopt(inband_pair[0], SOL_SOCKET, SO_RCVTIMEO, &timeout,
			   sizeof (timeout));
	}
	g_assert_cmpint(xmms_ctrl_v2_reader_read_any(&reader, inband_pair[0],
						     &header, &frame_data),
			==, XMMS_CTRL_READ_COMPLETE);
	g_assert_cmpuint(header.command, ==, CMD_SHUTDOWN_EVENT);
	{
		XmmsCtrlShutdownEvent decoded;

		g_assert_true(xmms_ctrl_v2_shutdown_event_decode(
			frame_data, header.length, &decoded));
		g_assert_cmpuint(decoded.reason, ==,
				 XMMS_CTRL_SHUTDOWN_INTENTIONAL);
	}
	g_free(frame_data);
	g_assert_true(test_pair_quiet(legacy_pair[0]));
	xmms_ctrl_v2_reader_clear(&reader);
	g_byte_array_free(frame, TRUE);
	close(legacy_pair[0]);
	close(inband_pair[0]);
	xmms_ctrl_registry_free(registry);
}

void register_ctrlserver_registry_client_tests(void)
{
	g_test_add_func("/ctrlserver/client-show-inband",
			test_registration_capabilities_and_client_show);
	g_test_add_func("/ctrlserver/client-show-legacy",
			test_client_show_refuses_legacy_registration);
	g_test_add_func("/ctrlserver/shutdown-broadcast",
			test_shutdown_broadcast_targets_inband_clients);
}
