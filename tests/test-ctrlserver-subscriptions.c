#include "test-ctrlserver-subscriptions.h"
#include "test-ctrlserver-reactor.h"
#include "../xmms/control_server.h"
#include "../xmms/control_reactor.h"
#include "../xmms/control_outbox.h"
#include "../xmms/control_subscriptions.h"

typedef struct
{
	gint session;
	gint listen_fd;
	struct sockaddr_un address;
	XmmsCtrlReactor *reactor;
	XmmsCtrlOutbox *outbox;
	XmmsCtrlSubscriptions *subscriptions;
	XmmsCtrlBackend backend;
	GThread *thread;
	volatile gint stop;
	GMutex lock;
	XmmsCtrlPlaybackSnapshot state;
}
HubServer;

static gboolean hub_snapshot(gpointer data,
			     XmmsCtrlPlaybackSnapshot *snapshot)
{
	HubServer *server = data;

	g_mutex_lock(&server->lock);
	*snapshot = server->state;
	g_mutex_unlock(&server->lock);
	return TRUE;
}

static gboolean hub_backend_subscribe(gpointer data, gint fd,
				      guint32 interests, GByteArray **reply)
{
	HubServer *server = data;

	return xmms_ctrl_subscriptions_subscribe(server->subscriptions,
						 fd, interests, reply);
}

static gboolean hub_backend_unsubscribe(gpointer data, gint fd)
{
	HubServer *server = data;

	xmms_ctrl_subscriptions_unsubscribe(server->subscriptions, fd);
	return TRUE;
}

static gboolean hub_backend_snapshot(gpointer data, GByteArray **reply)
{
	HubServer *server = data;

	return xmms_ctrl_subscriptions_snapshot(server->subscriptions,
						reply);
}

static void hub_client_closed(gint fd, gpointer data)
{
	HubServer *server = data;

	xmms_ctrl_subscriptions_remove_fd(server->subscriptions, fd);
}

static void hub_handle_v2(gint fd, const XmmsCtrlV2FrameHeader *hdr,
			  gpointer data, gpointer user_data)
{
	HubServer *server = user_data;
	GByteArray *reply = NULL;
	XmmsCtrlV2FrameHeader response = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_REPLY,
		0, hdr->request_id, hdr->command, 0
	};
	GByteArray *frame = NULL;

	if (hdr->command == CMD_PING)
		reply = g_byte_array_new();
	else if (hdr->command <= G_MAXUINT16 &&
		 xmms_ctrl_server_handles((guint16) hdr->command))
	{
		XmmsCtrlServeResult result = xmms_ctrl_process_packet(
			&server->backend, NULL, fd, (guint16) hdr->command,
			data, hdr->length, &reply);

		if (result == XMMS_CTRL_SERVE_ERROR)
			response.flags = XMMS_CTRL_V2_FLAG_REJECTED;
	}
	else
		response.flags = XMMS_CTRL_V2_FLAG_REJECTED;
	if (!reply)
		reply = g_byte_array_new();
	response.length = reply->len;
	if (xmms_ctrl_v2_frame_encode(&response, reply->data, reply->len,
				      &frame))
	{
		xmms_ctrl_outbox_queue_frame(server->outbox, fd, frame->data,
					     frame->len, TRUE);
		g_byte_array_free(frame, TRUE);
	}
	g_byte_array_free(reply, TRUE);
	g_free(data);
}

static gpointer hub_thread_main(gpointer data)
{
	HubServer *server = data;

	while (!g_atomic_int_get(&server->stop))
		xmms_ctrl_reactor_poll(server->reactor, server->listen_fd,
				       20, NULL, NULL);
	return NULL;
}

static void hub_start_with_session(HubServer *server, gint session)
{
	memset(server, 0, sizeof (*server));
	server->session = session;
	g_mutex_init(&server->lock);
	server->state.playback_id = 77;
	server->state.playlist_pos = 1;
	server->state.playlist_length = 3;
	server->state.state = XMMS_CTRL_PLAYBACK_PLAYING;
	g_strlcpy(server->state.title, "First", sizeof (server->state.title));
	server->listen_fd = subscription_listen(session, &server->address);
	server->reactor = xmms_ctrl_reactor_new(5000);
	server->outbox = xmms_ctrl_reactor_outbox(server->reactor);
	server->subscriptions =
		xmms_ctrl_subscriptions_new(server->outbox);
	xmms_ctrl_subscriptions_set_provider(server->subscriptions,
					     hub_snapshot, server);
	server->backend.user_data = server;
	server->backend.subscribe = hub_backend_subscribe;
	server->backend.unsubscribe = hub_backend_unsubscribe;
	server->backend.playback_snapshot = hub_backend_snapshot;
	xmms_ctrl_reactor_set_v2_handler(server->reactor, hub_handle_v2,
					 server);
	xmms_ctrl_reactor_set_client_closed(server->reactor,
					    hub_client_closed, server);
	server->thread = g_thread_new("hub-server", hub_thread_main,
				      server);
}

static void hub_start(HubServer *server)
{
	hub_start_with_session(server, subscription_session());
}

static void hub_stop(HubServer *server)
{
	g_atomic_int_set(&server->stop, 1);
	g_thread_join(server->thread);
	close(server->listen_fd);
	g_unlink(server->address.sun_path);
	xmms_ctrl_reactor_free(server->reactor);
	xmms_ctrl_subscriptions_free(server->subscriptions);
	g_mutex_clear(&server->lock);
}

static void hub_set_state(HubServer *server, guint32 state,
			  const gchar *title)
{
	g_mutex_lock(&server->lock);
	server->state.state = state;
	g_strlcpy(server->state.title, title,
		  sizeof (server->state.title));
	g_mutex_unlock(&server->lock);
}

static void test_follow_revisioned_snapshot(void)
{
	HubServer server;
	XmmsCtrlSubscription *subscription;
	XmmsCtrlSubscriptionEvent event;
	guint64 revision;

	hub_start(&server);
	subscription = xmms_ctrl_subscription_new(
		server.session, XMMS_CTRL_SUBSCRIBE_PLAYBACK |
		XMMS_CTRL_SUBSCRIBE_POSITION);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event,
						  2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_SNAPSHOT);
	g_assert_cmpstr(event.snapshot.title, ==, "First");
	g_assert_cmpuint(event.snapshot.state, ==,
			 XMMS_CTRL_PLAYBACK_PLAYING);
	g_assert_cmpuint(event.snapshot.playback_id, ==, 77);
	g_assert_false(event.resync);
	revision = event.snapshot.revision;

	hub_set_state(&server, XMMS_CTRL_PLAYBACK_PAUSED, "Second");
	xmms_ctrl_subscriptions_publish_playback(server.subscriptions);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event,
						  2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_PLAYBACK);
	g_assert_cmpstr(event.snapshot.title, ==, "Second");
	g_assert_cmpuint(event.snapshot.state, ==,
			 XMMS_CTRL_PLAYBACK_PAUSED);
	g_assert_cmpuint(event.snapshot.revision, ==, revision + 1);

	xmms_ctrl_subscriptions_publish_position(server.subscriptions, 77,
						 1234);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event,
						  2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_POSITION);
	g_assert_cmpuint(event.position.time_ms, ==, 1234);
	g_assert_cmpuint(event.position.playback_id, ==, 77);
	g_assert_cmpuint(event.snapshot.time_ms, ==, 1234);
	g_assert_true(xmms_ctrl_subscription_is_connected(subscription));
	xmms_ctrl_subscription_free(subscription);
	hub_stop(&server);
}

static void test_interest_filters(void)
{
	HubServer server;
	XmmsCtrlSubscription *playback;
	XmmsCtrlSubscription *position;
	XmmsCtrlSubscriptionEvent event;

	g_assert_null(xmms_ctrl_subscription_new(0, 0));
	g_assert_null(xmms_ctrl_subscription_new(0, 1u << 5));
	hub_start(&server);
	playback = xmms_ctrl_subscription_new(
		server.session, XMMS_CTRL_SUBSCRIBE_PLAYBACK);
	position = xmms_ctrl_subscription_new(
		server.session, XMMS_CTRL_SUBSCRIBE_POSITION);
	g_assert_true(xmms_ctrl_subscription_next(playback, &event, 2000));
	g_assert_true(xmms_ctrl_subscription_next(position, &event, 2000));

	xmms_ctrl_subscriptions_publish_position(server.subscriptions, 77,
						 500);
	g_assert_true(xmms_ctrl_subscription_next(position, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_POSITION);
	g_assert_false(xmms_ctrl_subscription_next(playback, &event, 100));

	hub_set_state(&server, XMMS_CTRL_PLAYBACK_PLAYING, "Next");
	xmms_ctrl_subscriptions_publish_playback(server.subscriptions);
	g_assert_true(xmms_ctrl_subscription_next(playback, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_PLAYBACK);
	g_assert_false(xmms_ctrl_subscription_next(position, &event, 100));
	xmms_ctrl_subscription_free(playback);
	xmms_ctrl_subscription_free(position);
	hub_stop(&server);
}

static void test_replacement_core(void)
{
	HubServer first;
	HubServer second;
	gint session = subscription_session();
	XmmsCtrlSubscription *subscription;
	XmmsCtrlSubscriptionEvent event;
	XmmsCtrlV2HelloReply old_hello;
	guint64 old_generation;

	hub_start_with_session(&first, session);
	subscription = xmms_ctrl_subscription_new(
		session, XMMS_CTRL_SUBSCRIBE_PLAYBACK);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpstr(event.snapshot.title, ==, "First");
	old_hello = event.hello;
	old_generation = xmms_ctrl_subscription_generation(subscription);
	hub_stop(&first);

	hub_start_with_session(&second, session);
	hub_set_state(&second, XMMS_CTRL_PLAYBACK_PLAYING, "Replacement");
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 3000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_SNAPSHOT);
	g_assert_true(event.replaced);
	g_assert_true(event.reconnected);
	g_assert_true(event.resync);
	g_assert_cmpstr(event.snapshot.title, ==, "Replacement");
	g_assert_true(memcmp(old_hello.instance_id, event.hello.instance_id,
			     XMMS_CTRL_INSTANCE_ID_SIZE) != 0);
	g_assert_cmpuint(xmms_ctrl_subscription_generation(subscription), ==,
			 old_generation + 1);
	hub_set_state(&second, XMMS_CTRL_PLAYBACK_PLAYING, "Updated");
	xmms_ctrl_subscriptions_publish_playback(second.subscriptions);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_PLAYBACK);
	g_assert_cmpstr(event.snapshot.title, ==, "Updated");
	xmms_ctrl_subscription_free(subscription);
	hub_stop(&second);
}

static void test_intentional_exit(void)
{
	HubServer server;
	XmmsCtrlSubscription *subscription;
	XmmsCtrlSubscriptionEvent event;

	hub_start(&server);
	subscription = xmms_ctrl_subscription_new(
		server.session, XMMS_CTRL_SUBSCRIBE_PLAYBACK);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	xmms_ctrl_subscriptions_publish_shutdown(server.subscriptions,
						 XMMS_CTRL_SHUTDOWN_INTENTIONAL);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_SHUTDOWN);
	g_assert_cmpuint(event.shutdown_reason, ==,
			 XMMS_CTRL_SHUTDOWN_INTENTIONAL);
	g_assert_false(xmms_ctrl_subscription_is_connected(subscription));
	g_assert_false(xmms_ctrl_subscription_next(subscription, &event, 100));
	xmms_ctrl_subscription_free(subscription);
	hub_stop(&server);
}

typedef struct
{
	XmmsCtrlV2Client *client;
	volatile gint shutdown_seen;
	volatile gint events;
}
SlowReader;

static gpointer slow_reader_main(gpointer data)
{
	SlowReader *reader = data;
	XmmsCtrlV2Reply event = { { 0 }, NULL };
	g_usleep(100000);
	for (;;)
	{
		XmmsCtrlV2Outcome outcome =
			xmms_ctrl_v2_client_next_event(reader->client,
						       &event, 1000);
		if (outcome != XMMS_CTRL_V2_OUTCOME_OK)
			break;
		g_atomic_int_inc(&reader->events);
		if (event.header.command == CMD_SHUTDOWN_EVENT &&
		    event.header.type == XMMS_CTRL_V2_FRAME_EVENT)
		{
			XmmsCtrlShutdownEvent shutdown;
			g_assert_true(xmms_ctrl_v2_shutdown_event_decode(
				event.data, event.header.length, &shutdown));
			g_assert_cmpuint(shutdown.reason, ==,
					 XMMS_CTRL_SHUTDOWN_INTENTIONAL);
			g_atomic_int_set(&reader->shutdown_seen, 1);
			g_free(event.data);
			break;
		}
		g_free(event.data);
	}
	return NULL;
}
static void test_shutdown_reaches_slow_peer(void)
{
	HubServer server;
	XmmsCtrlV2Client *client;
	XmmsCtrlV2HelloReply hello = { 0 };
	XmmsCtrlSubscribeRequest request = {
		XMMS_CTRL_SUBSCRIBE_PLAYBACK, 0
	};
	guint8 payload[XMMS_CTRL_SUBSCRIBE_REQUEST_SIZE];
	XmmsCtrlV2Reply reply = { { 0 }, NULL };
	GThread *reader_thread;
	SlowReader reader = { 0 };
	gint fd;
	gint small = 4096;
	guint i;
	hub_start(&server);
	fd = ctrl_test_connect(&server.address);
	ctrl_test_set_recv_timeout(fd, 2000);
	{
		gint rc = setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &small,
				     sizeof (small));
		g_assert_cmpint(rc, ==, 0);
	}
	g_assert_cmpint(xmms_ctrl_v2_handshake(
		fd, 2, 2, XMMS_CTRL_V2_CAP_PING |
		XMMS_CTRL_V2_CAP_SUBSCRIPTIONS, &hello, 2000), ==,
		XMMS_CTRL_V2_HANDSHAKE_OK);
	client = xmms_ctrl_v2_client_new(fd);
	xmms_ctrl_v2_subscribe_request_encode(&request, payload);
	g_assert_cmpint(xmms_ctrl_v2_client_request(
		client, CMD_SUBSCRIBE, payload, sizeof (payload), &reply,
		2000), ==, XMMS_CTRL_V2_OUTCOME_OK);
	g_free(reply.data);
	g_atomic_int_set(&server.stop, 1);
	g_thread_join(server.thread);
	hub_set_state(&server, XMMS_CTRL_PLAYBACK_PLAYING, "Slow");
	for (i = 0; i < 750; i++)
		xmms_ctrl_subscriptions_publish_playback(server.subscriptions);
	xmms_ctrl_subscriptions_publish_shutdown(server.subscriptions,
						 XMMS_CTRL_SHUTDOWN_INTENTIONAL);
	reader.client = client;
	reader_thread = g_thread_new("slow-reader", slow_reader_main,
				     &reader);
	g_assert_true(xmms_ctrl_reactor_flush(server.reactor, 2000));
	g_thread_join(reader_thread);
	{
		gint seen = g_atomic_int_get(&reader.shutdown_seen);
		gint events = g_atomic_int_get(&reader.events);
		g_assert_true(seen != 0);
		g_assert_cmpint(events, >, 750);
	}
	g_assert_cmpuint(xmms_ctrl_outbox_pending_count(
		server.outbox), ==, 0);
	xmms_ctrl_v2_client_free(client);
	close(server.listen_fd);
	g_unlink(server.address.sun_path);
	xmms_ctrl_reactor_free(server.reactor);
	xmms_ctrl_subscriptions_free(server.subscriptions);
	g_mutex_clear(&server.lock);
}
static void test_position_only_resyncs_after_playback_change(void)
{
	HubServer server;
	XmmsCtrlSubscription *subscription;
	XmmsCtrlSubscriptionEvent event;
	hub_start(&server);
	subscription = xmms_ctrl_subscription_new(
		server.session, XMMS_CTRL_SUBSCRIBE_POSITION);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpuint(event.snapshot.playback_id, ==, 77);
	g_mutex_lock(&server.lock);
	server.state.playback_id = 88;
	server.state.title[0] = '\0';
	g_strlcpy(server.state.title, "Position Changed",
		  sizeof (server.state.title));
	g_mutex_unlock(&server.lock);
	xmms_ctrl_subscriptions_publish_position(server.subscriptions, 88, 500);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_SNAPSHOT);
	g_assert_true(event.resync);
	g_assert_cmpuint(event.snapshot.playback_id, ==, 88);
	g_assert_cmpstr(event.snapshot.title, ==, "Position Changed");
	xmms_ctrl_subscriptions_publish_position(server.subscriptions, 88, 900);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_POSITION);
	g_assert_cmpuint(event.position.time_ms, ==, 900);
	g_assert_cmpuint(event.position.playback_id, ==, 88);
	xmms_ctrl_subscription_free(subscription);
	hub_stop(&server);
}
static void test_missed_playback_state_resyncs_on_position(void)
{
	HubServer server;
	XmmsCtrlSubscription *subscription;
	XmmsCtrlSubscriptionEvent event;
	hub_start(&server);
	subscription = xmms_ctrl_subscription_new(
		server.session, XMMS_CTRL_SUBSCRIBE_PLAYBACK |
		XMMS_CTRL_SUBSCRIBE_POSITION);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpuint(event.snapshot.playback_id, ==, 77);
	g_mutex_lock(&server.lock);
	server.state.playback_id = 99;
	g_strlcpy(server.state.title, "No State Event",
		  sizeof (server.state.title));
	g_mutex_unlock(&server.lock);
	xmms_ctrl_subscriptions_publish_position(server.subscriptions, 99, 700);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_SNAPSHOT);
	g_assert_true(event.resync);
	g_assert_cmpuint(event.snapshot.playback_id, ==, 99);
	g_assert_cmpstr(event.snapshot.title, ==, "No State Event");
	xmms_ctrl_subscriptions_publish_position(server.subscriptions, 99, 800);
	g_assert_true(xmms_ctrl_subscription_next(subscription, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_POSITION);
	g_assert_cmpuint(event.position.time_ms, ==, 800);
	xmms_ctrl_subscription_free(subscription);
	hub_stop(&server);
}
void register_ctrlserver_subscription_tests(void);
void register_ctrlserver_subscription_tests(void)
{
	g_test_add_func("/ctrlserver/subscription-shutdown-slow-peer",
			test_shutdown_reaches_slow_peer);
	g_test_add_func("/ctrlserver/subscription-position-only-resync",
			test_position_only_resyncs_after_playback_change);
	g_test_add_func("/ctrlserver/subscription-missed-state-resync",
			test_missed_playback_state_resyncs_on_position);
	g_test_add_func("/ctrlserver/subscription-revisioned-snapshot",
			test_follow_revisioned_snapshot);
	g_test_add_func("/ctrlserver/subscription-interest-filters",
			test_interest_filters);
	g_test_add_func("/ctrlserver/subscription-replacement-core",
			test_replacement_core);
	g_test_add_func("/ctrlserver/subscription-intentional-exit",
			test_intentional_exit);
}
