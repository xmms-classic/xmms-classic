#include "test-ctrlserver-subscriptions.h"

typedef enum
{
	SCRIPT_GAP,
	SCRIPT_POSITION_GAP,
	SCRIPT_RECONNECT,
	SCRIPT_LEGACY,
	SCRIPT_UNSUPPORTED
}
ScriptMode;

typedef struct
{
	gint session;
	gint listen_fd;
	struct sockaddr_un address;
	GThread *thread;
	volatile gint stop;
	ScriptMode mode;
	guint8 instance_id[XMMS_CTRL_INSTANCE_ID_SIZE];
}
ScriptServer;

static gint accept_until(gint listen_fd, volatile gint *stop)
{
	for (;;)
	{
		struct pollfd pfd = { listen_fd, POLLIN, 0 };
		gint ready = poll(&pfd, 1, 20);

		if (g_atomic_int_get(stop))
			return -1;
		if (ready > 0 && (pfd.revents & POLLIN))
			return accept(listen_fd, NULL, NULL);
	}
}

static void hold_until(gint fd, volatile gint *stop)
{
	while (!g_atomic_int_get(stop))
	{
		struct pollfd pfd = { fd, POLLIN, 0 };

		if (poll(&pfd, 1, 20) > 0 && (pfd.revents & (POLLHUP | POLLERR)))
			break;
	}
}

static void script_handle_subscribe(gint fd, XmmsCtrlV2Reader *reader,
				    ScriptServer *server, guint64 revision,
				    const gchar *title)
{
	XmmsCtrlV2FrameHeader header;
	gpointer data = NULL;

	g_assert_true(subscription_read_request(fd, reader, &header, &data));
	g_assert_cmpuint(header.command, ==, CMD_SUBSCRIBE);
	g_free(data);
	data = NULL;
	subscription_snapshot_send(fd, header.request_id, header.command,
				   revision, 0, 10, title);
}

static void script_gap(gint fd, ScriptServer *server)
{
	XmmsCtrlV2Reader reader;
	XmmsCtrlV2FrameHeader event = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_EVENT,
		0, 0, CMD_PLAYBACK_STATE, XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE
	};
	XmmsCtrlPlaybackSnapshot snapshot = { 0 };
	XmmsCtrlV2FrameHeader header;
	gpointer data = NULL;
	guint8 payload[XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE];

	subscription_server_handshake(fd, server->instance_id,
				      XMMS_CTRL_V2_CAP_PING |
				      XMMS_CTRL_V2_CAP_SUBSCRIPTIONS);
	xmms_ctrl_v2_reader_init(&reader);
	script_handle_subscribe(fd, &reader, server, 1, "Before");
	snapshot.revision = 3;
	snapshot.playback_id = 10;
	snapshot.state = XMMS_CTRL_PLAYBACK_PLAYING;
	g_strlcpy(snapshot.title, "Dropped", sizeof (snapshot.title));
	xmms_ctrl_v2_playback_snapshot_encode(&snapshot, payload);
	g_assert_true(xmms_ctrl_v2_send_frame(fd, &event, payload,
					      sizeof (payload)));
	g_assert_true(subscription_read_request(fd, &reader, &header, &data));
	g_assert_cmpuint(header.command, ==, CMD_PLAYBACK_SNAPSHOT);
	g_free(data);
	subscription_snapshot_send(fd, header.request_id, header.command,
				   3, 0, 10, "Recovered");
	hold_until(fd, &server->stop);
	xmms_ctrl_v2_reader_clear(&reader);
	close(fd);
}

static void send_position_frame(gint fd, guint64 revision, guint64 playback_id,
				guint32 time_ms)
{
	XmmsCtrlPlaybackPosition position = {
		revision, playback_id, time_ms, 0
	};
	XmmsCtrlV2FrameHeader event = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_EVENT,
		0, 0, CMD_PLAYBACK_POSITION, XMMS_CTRL_PLAYBACK_POSITION_SIZE
	};
	guint8 payload[XMMS_CTRL_PLAYBACK_POSITION_SIZE];

	xmms_ctrl_v2_playback_position_encode(&position, payload);
	g_assert_true(xmms_ctrl_v2_send_frame(fd, &event, payload,
					      sizeof (payload)));
}

static void script_position_gap(gint fd, ScriptServer *server)
{
	XmmsCtrlV2Reader reader;
	XmmsCtrlV2FrameHeader header;
	gpointer data = NULL;

	subscription_server_handshake(fd, server->instance_id,
				      XMMS_CTRL_V2_CAP_PING |
				      XMMS_CTRL_V2_CAP_SUBSCRIPTIONS);
	xmms_ctrl_v2_reader_init(&reader);
	script_handle_subscribe(fd, &reader, server, 1, "Before");
	send_position_frame(fd, 3, 10, 900);
	g_assert_true(subscription_read_request(fd, &reader, &header, &data));
	g_assert_cmpuint(header.command, ==, CMD_PLAYBACK_SNAPSHOT);
	g_free(data);
	subscription_snapshot_send(fd, header.request_id, header.command,
				   1, 3, 10, "Recovered Position");
	send_position_frame(fd, 4, 10, 1000);
	hold_until(fd, &server->stop);
	xmms_ctrl_v2_reader_clear(&reader);
	close(fd);
}

static void script_reconnect(gint fd, ScriptServer *server, gint pass)
{
	XmmsCtrlV2Reader reader;

	subscription_server_handshake(fd, server->instance_id,
				      XMMS_CTRL_V2_CAP_PING |
				      XMMS_CTRL_V2_CAP_SUBSCRIPTIONS);
	xmms_ctrl_v2_reader_init(&reader);
	script_handle_subscribe(fd, &reader, server,
				pass == 0 ? 1 : 2,
				pass == 0 ? "First" : "Second");
	xmms_ctrl_v2_reader_clear(&reader);
	if (pass == 0)
	{
		close(fd);
		return;
	}
	hold_until(fd, &server->stop);
	close(fd);
}

static gpointer script_thread_main(gpointer data)
{
	ScriptServer *server = data;

	for (;;)
	{
		gint fd = accept_until(server->listen_fd, &server->stop);

		if (fd < 0)
			break;
		switch (server->mode)
		{
		case SCRIPT_GAP:
			script_gap(fd, server);
			break;
		case SCRIPT_POSITION_GAP:
			script_position_gap(fd, server);
			break;
		case SCRIPT_RECONNECT:
			script_reconnect(fd, server, 0);
			fd = accept_until(server->listen_fd, &server->stop);
			if (fd >= 0)
				script_reconnect(fd, server, 1);
			break;
		case SCRIPT_LEGACY:
		{
			ClientPktHeader hdr;
			gpointer payload = NULL;

			g_assert_true(xmms_ctrl_recv_request_timeout(
				fd, &hdr, &payload, 2000));
			g_free(payload);
			g_assert_true(xmms_ctrl_send_ack(fd));
			close(fd);
			break;
		}
		case SCRIPT_UNSUPPORTED:
			subscription_server_handshake(
				fd, server->instance_id,
				XMMS_CTRL_V2_CAP_PING);
			close(fd);
			break;
		}
		if (server->mode != SCRIPT_LEGACY &&
		    server->mode != SCRIPT_UNSUPPORTED)
			break;
	}
	return NULL;
}

static void script_start(ScriptServer *server, ScriptMode mode)
{
	memset(server, 0, sizeof (*server));
	server->mode = mode;
	server->session = subscription_session();
	xmms_ctrl_v2_generate_instance_id(server->instance_id);
	server->listen_fd = subscription_listen(server->session,
					       &server->address);
	server->thread = g_thread_new("script-server", script_thread_main,
				      server);
}

static void script_stop(ScriptServer *server)
{
	g_atomic_int_set(&server->stop, 1);
	g_thread_join(server->thread);
	close(server->listen_fd);
	g_unlink(server->address.sun_path);
}

static void test_dropped_revision_resync(void)
{
	ScriptServer server;
	XmmsCtrlSubscription *subscription;
	XmmsCtrlSubscriptionEvent event;

	script_start(&server, SCRIPT_GAP);
	subscription = xmms_ctrl_subscription_new(
		server.session, XMMS_CTRL_SUBSCRIBE_PLAYBACK);
	g_assert_nonnull(subscription);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_SNAPSHOT);
	g_assert_cmpuint(event.snapshot.revision, ==, 1);
	g_assert_cmpstr(event.snapshot.title, ==, "Before");
	g_assert_false(event.resync);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_SNAPSHOT);
	g_assert_true(event.resync);
	g_assert_false(event.replaced);
	g_assert_cmpuint(event.snapshot.revision, ==, 3);
	g_assert_cmpstr(event.snapshot.title, ==, "Recovered");
	xmms_ctrl_subscription_free(subscription);
	script_stop(&server);
}

static void test_reconnect_same_core(void)
{
	ScriptServer server;
	XmmsCtrlSubscription *subscription;
	XmmsCtrlSubscriptionEvent event;

	script_start(&server, SCRIPT_RECONNECT);
	subscription = xmms_ctrl_subscription_new(
		server.session, XMMS_CTRL_SUBSCRIBE_PLAYBACK);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_SNAPSHOT);
	g_assert_cmpstr(event.snapshot.title, ==, "First");
	g_assert_cmpuint(xmms_ctrl_subscription_generation(subscription), ==,
			 1);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 3000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_SNAPSHOT);
	g_assert_true(event.reconnected);
	g_assert_true(event.resync);
	g_assert_false(event.replaced);
	g_assert_cmpuint(event.snapshot.revision, ==, 2);
	g_assert_cmpstr(event.snapshot.title, ==, "Second");
	g_assert_cmpuint(xmms_ctrl_subscription_generation(subscription), ==,
			 1);
	xmms_ctrl_subscription_free(subscription);
	script_stop(&server);
}

static void test_legacy_and_unsupported_fallback(void)
{
	ScriptServer server;
	XmmsCtrlSubscription *subscription;
	XmmsCtrlSubscriptionEvent event;

	script_start(&server, SCRIPT_LEGACY);
	subscription = xmms_ctrl_subscription_new(
		server.session, XMMS_CTRL_SUBSCRIBE_PLAYBACK);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_LEGACY);
	g_assert_false(xmms_ctrl_subscription_next(subscription, &event, 100));
	xmms_ctrl_subscription_free(subscription);
	script_stop(&server);

	script_start(&server, SCRIPT_UNSUPPORTED);
	subscription = xmms_ctrl_subscription_new(
		server.session, XMMS_CTRL_SUBSCRIBE_PLAYBACK);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_UNSUPPORTED);
	g_assert_false(xmms_ctrl_subscription_next(subscription, &event, 100));
	xmms_ctrl_subscription_free(subscription);
	script_stop(&server);
}

static void test_dropped_position_revision_resync(void)
{
	ScriptServer server;
	XmmsCtrlSubscription *subscription;
	XmmsCtrlSubscriptionEvent event;

	script_start(&server, SCRIPT_POSITION_GAP);
	subscription = xmms_ctrl_subscription_new(
		server.session, XMMS_CTRL_SUBSCRIBE_POSITION);
	g_assert_nonnull(subscription);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_SNAPSHOT);
	g_assert_cmpuint(event.snapshot.playback_id, ==, 10);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_SNAPSHOT);
	g_assert_true(event.resync);
	g_assert_cmpuint(event.snapshot.position_revision, ==, 3);
	g_assert_cmpstr(event.snapshot.title, ==, "Recovered Position");
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_POSITION);
	g_assert_cmpuint(event.position.revision, ==, 4);
	g_assert_cmpuint(event.position.time_ms, ==, 1000);
	xmms_ctrl_subscription_free(subscription);
	script_stop(&server);
}

void register_ctrlsubscription_client_tests(void);
void register_ctrlsubscription_client_tests(void)
{
	g_test_add_func("/ctrlserver/subscription-dropped-revision-resync",
			test_dropped_revision_resync);
	g_test_add_func("/ctrlserver/subscription-dropped-position-resync",
			test_dropped_position_revision_resync);
	g_test_add_func("/ctrlserver/subscription-reconnect-same-core",
			test_reconnect_same_core);
	g_test_add_func("/ctrlserver/subscription-legacy-and-unsupported",
			test_legacy_and_unsupported_fallback);
}
