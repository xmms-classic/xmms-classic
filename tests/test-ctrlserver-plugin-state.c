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
	guint16 plugin_flags;
}
PluginHub;

static GPtrArray *hub_plugin_list(gpointer data)
{
	PluginHub *hub = data;
	GPtrArray *plugins = g_ptr_array_new_with_free_func(
		xmms_ctrl_plugin_info_free);
	guint16 flags;

	g_mutex_lock(&hub->lock);
	flags = hub->plugin_flags;
	g_mutex_unlock(&hub->lock);
	g_ptr_array_add(plugins, xmms_ctrl_plugin_info_new(
		0, XMMS_CTRL_PLUGIN_GENERAL, flags,
		"libgeneral.so", "General   [libgeneral.so]"));
	return plugins;
}

static gboolean hub_playback(gpointer data, XmmsCtrlPlaybackSnapshot *snapshot)
{
	(void) data;
	memset(snapshot, 0, sizeof (*snapshot));
	snapshot->playback_id = 1;
	return TRUE;
}

static gboolean hub_subscribe(gpointer data, gint fd, guint32 interests,
			      GByteArray **reply)
{
	PluginHub *hub = data;

	return xmms_ctrl_subscriptions_subscribe(hub->subscriptions, fd,
						 interests, reply);
}

static gboolean hub_unsubscribe(gpointer data, gint fd)
{
	PluginHub *hub = data;

	xmms_ctrl_subscriptions_unsubscribe(hub->subscriptions, fd);
	return TRUE;
}

static gboolean hub_plugin_snapshot(gpointer data, GByteArray **reply)
{
	PluginHub *hub = data;

	return xmms_ctrl_subscriptions_plugin_snapshot(hub->subscriptions,
						       reply);
}

static void hub_client_closed(gint fd, gpointer data)
{
	PluginHub *hub = data;

	xmms_ctrl_subscriptions_remove_fd(hub->subscriptions, fd);
}

static void hub_handle_v2(gint fd, const XmmsCtrlV2FrameHeader *hdr,
			  gpointer data, gpointer user_data)
{
	PluginHub *hub = user_data;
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
			&hub->backend, NULL, fd, (guint16) hdr->command,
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
		xmms_ctrl_outbox_queue_frame(hub->outbox, fd, frame->data,
					     frame->len, TRUE);
		g_byte_array_free(frame, TRUE);
	}
	g_byte_array_free(reply, TRUE);
	g_free(data);
}

static gpointer hub_thread_main(gpointer data)
{
	PluginHub *hub = data;

	while (!g_atomic_int_get(&hub->stop))
		xmms_ctrl_reactor_poll(hub->reactor, hub->listen_fd, 20,
				       NULL, NULL);
	return NULL;
}

static void hub_start(PluginHub *hub)
{
	memset(hub, 0, sizeof (*hub));
	hub->session = subscription_session();
	g_mutex_init(&hub->lock);
	hub->listen_fd = subscription_listen(hub->session, &hub->address);
	hub->reactor = xmms_ctrl_reactor_new(5000);
	hub->outbox = xmms_ctrl_reactor_outbox(hub->reactor);
	hub->subscriptions = xmms_ctrl_subscriptions_new(hub->outbox);
	xmms_ctrl_subscriptions_set_provider(hub->subscriptions,
					     hub_playback, NULL);
	xmms_ctrl_subscriptions_set_plugin_provider(
		hub->subscriptions, hub_plugin_list, hub);
	hub->backend.user_data = hub;
	hub->backend.subscribe = hub_subscribe;
	hub->backend.unsubscribe = hub_unsubscribe;
	hub->backend.plugin_state_snapshot = hub_plugin_snapshot;
	xmms_ctrl_reactor_set_v2_handler(hub->reactor, hub_handle_v2, hub);
	xmms_ctrl_reactor_set_client_closed(hub->reactor,
					    hub_client_closed, hub);
	hub->thread = g_thread_new("plugin-hub", hub_thread_main, hub);
}

static void hub_stop(PluginHub *hub)
{
	g_atomic_int_set(&hub->stop, 1);
	g_thread_join(hub->thread);
	close(hub->listen_fd);
	g_unlink(hub->address.sun_path);
	xmms_ctrl_reactor_free(hub->reactor);
	xmms_ctrl_subscriptions_free(hub->subscriptions);
	g_mutex_clear(&hub->lock);
}

static void set_plugin_flags(PluginHub *hub, guint16 flags)
{
	g_mutex_lock(&hub->lock);
	hub->plugin_flags = flags;
	g_mutex_unlock(&hub->lock);
}

static void test_plugin_state_snapshot(void)
{
	PluginHub hub;
	XmmsCtrlSubscription *plugins;
	XmmsCtrlSubscription *playback;
	XmmsCtrlSubscriptionEvent event;
	XmmsCtrlPluginStateItem *item;

	hub_start(&hub);
	plugins = xmms_ctrl_subscription_new(
		hub.session, XMMS_CTRL_SUBSCRIBE_PLUGINS);
	playback = xmms_ctrl_subscription_new(
		hub.session, XMMS_CTRL_SUBSCRIBE_PLAYBACK);
	g_assert_nonnull(plugins);
	g_assert_true(xmms_ctrl_subscription_next(plugins, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_PLUGIN_SNAPSHOT);
	g_assert_cmpuint(event.plugin.revision, ==, 0);
	g_assert_cmpuint(event.plugin.items->len, ==, 1);
	item = g_ptr_array_index(event.plugin.items, 0);
	g_assert_cmpuint(item->category, ==, XMMS_CTRL_PLUGIN_GENERAL);
	g_assert_cmpuint(item->flags, ==, 0);
	g_assert_cmpstr(item->identity, ==, "libgeneral.so");
	xmms_ctrl_subscription_event_clear(&event);

	g_assert_true(xmms_ctrl_subscription_next(playback, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_SNAPSHOT);
	xmms_ctrl_subscription_event_clear(&event);

	set_plugin_flags(&hub, XMMS_CTRL_PLUGIN_ENABLED);
	xmms_ctrl_subscriptions_publish_plugins(hub.subscriptions);
	g_assert_true(xmms_ctrl_subscription_next(plugins, &event, 2000));
	g_assert_cmpint(event.kind, ==,
			XMMS_CTRL_SUBSCRIPTION_EVENT_PLUGIN_STATE);
	g_assert_cmpuint(event.plugin.revision, ==, 1);
	item = g_ptr_array_index(event.plugin.items, 0);
	g_assert_cmpuint(item->flags, ==, XMMS_CTRL_PLUGIN_ENABLED);
	xmms_ctrl_subscription_event_clear(&event);
	g_assert_false(xmms_ctrl_subscription_next(playback, &event, 100));

	set_plugin_flags(&hub, XMMS_CTRL_PLUGIN_SELECTED);
	xmms_ctrl_subscriptions_publish_plugins(hub.subscriptions);
	g_assert_true(xmms_ctrl_subscription_next(plugins, &event, 2000));
	g_assert_cmpuint(event.plugin.revision, ==, 2);
	item = g_ptr_array_index(event.plugin.items, 0);
	g_assert_cmpuint(item->flags, ==, XMMS_CTRL_PLUGIN_SELECTED);
	xmms_ctrl_subscription_event_clear(&event);
	xmms_ctrl_subscription_free(plugins);
	xmms_ctrl_subscription_free(playback);
	hub_stop(&hub);
}

static gboolean read_v2_reply(gint fd, XmmsCtrlV2Reader *reader,
			      XmmsCtrlV2FrameHeader *reply, gpointer *data)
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
		result = xmms_ctrl_v2_reader_read_type(
			reader, fd, XMMS_CTRL_V2_FRAME_REPLY, reply, data);
		if (result == XMMS_CTRL_READ_COMPLETE)
			return TRUE;
		if (result == XMMS_CTRL_READ_ERROR)
			return FALSE;
	}
}

static void expect_v2_reply(XmmsCtrlV2Reader *reader, gint fd,
			    guint32 request_id, guint32 command,
			    guint16 expected_flags)
{
	XmmsCtrlV2FrameHeader reply;
	gpointer data = NULL;

	g_assert_true(read_v2_reply(fd, reader, &reply, &data));
	g_assert_cmpuint(reply.request_id, ==, request_id);
	g_assert_cmpuint(reply.command, ==, command);
	g_assert_cmpuint(reply.flags & expected_flags, ==,
			 expected_flags);
	g_free(data);
}

static void test_plugin_state_capability_enforced(void)
{
	PluginHub hub;
	XmmsCtrlV2HelloReply hello = { 0 };
	XmmsCtrlV2Reader reader;
	XmmsCtrlV2FrameHeader request = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_REQUEST,
		0, 1, CMD_PLUGIN_STATE_SNAPSHOT, 0
	};
	XmmsCtrlSubscribeRequest subscribe = {
		XMMS_CTRL_SUBSCRIBE_PLUGINS, 0
	};
	guint8 payload[XMMS_CTRL_SUBSCRIBE_REQUEST_SIZE];
	gint fd;
	gint connected;

	hub_start(&hub);
	fd = socket(AF_UNIX, SOCK_STREAM, 0);
	g_assert_cmpint(fd, >=, 0);
	connected = connect(fd, (struct sockaddr *) &hub.address,
			    sizeof (hub.address));
	g_assert_cmpint(connected, ==, 0);
	g_assert_cmpint(xmms_ctrl_v2_handshake(
		fd, 2, 2, XMMS_CTRL_V2_CAP_PING |
		XMMS_CTRL_V2_CAP_SUBSCRIPTIONS, &hello, 2000), ==,
		XMMS_CTRL_V2_HANDSHAKE_OK);
	g_assert_cmpuint(hello.capabilities &
			 XMMS_CTRL_V2_CAP_PING, ==,
			 XMMS_CTRL_V2_CAP_PING);
	g_assert_cmpuint(hello.capabilities &
			 XMMS_CTRL_V2_CAP_SUBSCRIPTIONS, ==,
			 XMMS_CTRL_V2_CAP_SUBSCRIPTIONS);
	g_assert_cmpuint(hello.capabilities &
			 XMMS_CTRL_V2_CAP_PLUGIN_STATE, ==, 0);
	xmms_ctrl_v2_reader_init(&reader);
	g_assert_true(xmms_ctrl_v2_send_frame(fd, &request, NULL, 0));
	expect_v2_reply(&reader, fd, 1, CMD_PLUGIN_STATE_SNAPSHOT,
			XMMS_CTRL_V2_FLAG_REJECTED);

	xmms_ctrl_v2_subscribe_request_encode(&subscribe, payload);
	request.request_id = 2;
	request.command = CMD_SUBSCRIBE;
	request.length = sizeof (payload);
	g_assert_true(xmms_ctrl_v2_send_frame(fd, &request, payload,
					      sizeof (payload)));
	expect_v2_reply(&reader, fd, 2, CMD_SUBSCRIBE,
			XMMS_CTRL_V2_FLAG_REJECTED);

	subscribe.interests = XMMS_CTRL_SUBSCRIBE_PLAYBACK;
	xmms_ctrl_v2_subscribe_request_encode(&subscribe, payload);
	request.request_id = 3;
	g_assert_true(xmms_ctrl_v2_send_frame(fd, &request, payload,
					      sizeof (payload)));
	expect_v2_reply(&reader, fd, 3, CMD_SUBSCRIBE, 0);
	xmms_ctrl_v2_reader_clear(&reader);
	close(fd);
	hub_stop(&hub);
}

void register_ctrlserver_plugin_state_tests(void);
void register_ctrlserver_plugin_state_tests(void)
{
	g_test_add_func("/ctrlserver/plugin-state-snapshot",
			test_plugin_state_snapshot);
	g_test_add_func("/ctrlserver/plugin-state-capability",
			test_plugin_state_capability_enforced);
}
