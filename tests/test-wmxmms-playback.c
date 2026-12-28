#include <errno.h>
#include <glib.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

#include "test-ctrlserver-subscriptions.h"
#include "wmxmms/playback_client.h"

typedef enum
{
	WMX_SCRIPT_UPDATE,
	WMX_SCRIPT_LEGACY,
	WMX_SCRIPT_UNSUPPORTED,
	WMX_SCRIPT_REPLACEMENT,
	WMX_SCRIPT_SHUTDOWN
}
WmxScript;

typedef struct
{
	WmxScript script;
	gint session;
	gint listen_fd;
	struct sockaddr_un address;
	GThread *thread;
	volatile gint stop;
	gint accepts;
	GMutex lock;
	guint8 first_instance[XMMS_CTRL_INSTANCE_ID_SIZE];
}
WmxTestServer;

static void test_server_start_connection(WmxTestServer *server, gint *fd,
					 const guint8 *instance,
					 guint32 capabilities)
{
	XmmsCtrlV2HelloRequest request;
	XmmsCtrlV2HelloReply reply;
	XmmsCtrlV2FrameHeader hello = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_REPLY,
		0, 0, CMD_V2_HELLO, XMMS_CTRL_V2_HELLO_REPLY_SIZE
	};
	guint8 payload[XMMS_CTRL_V2_HELLO_REPLY_SIZE];
	ClientPktHeader hdr;
	gpointer data = NULL;

	g_assert_true(xmms_ctrl_recv_request_timeout(*fd, &hdr, &data, 2000));
	g_assert_cmpuint(hdr.command, ==, CMD_PING);
	g_assert_true(xmms_ctrl_v2_probe_decode(data, hdr.data_length,
						&request));
	g_assert_true(xmms_ctrl_v2_negotiate(&request, capabilities,
					     instance, &reply));
	xmms_ctrl_v2_hello_reply_encode(&reply, payload);
	g_assert_true(xmms_ctrl_v2_send_frame(*fd, &hello, payload,
					      sizeof (payload)));
	g_free(data);
}

static void server_subscribe_reply(gint fd, XmmsCtrlV2Reader *reader,
				   guint64 revision, guint64 position_revision,
				   guint64 playback_id, guint32 state,
				   const gchar *title)
{
	XmmsCtrlV2FrameHeader header;
	gpointer data = NULL;

	g_assert_true(subscription_read_request(fd, reader, &header, &data));
	g_assert_cmpuint(header.command, ==, CMD_SUBSCRIBE);
	g_free(data);
	subscription_snapshot_send(fd, header.request_id, header.command,
				   revision, position_revision, playback_id,
				   title);
	(void) state;
}

static void send_snapshot_event(gint fd, guint64 revision,
				guint64 position_revision,
				guint64 playback_id, guint32 state,
				const gchar *title)
{
	XmmsCtrlPlaybackSnapshot snapshot = { 0 };
	XmmsCtrlV2FrameHeader event = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_EVENT,
		0, 0, CMD_PLAYBACK_STATE, XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE
	};
	guint8 payload[XMMS_CTRL_PLAYBACK_SNAPSHOT_SIZE];

	snapshot.revision = revision;
	snapshot.position_revision = position_revision;
	snapshot.playback_id = playback_id;
	snapshot.playlist_pos = 3;
	snapshot.playlist_length = 6;
	snapshot.state = state;
	snapshot.time_ms = 200;
	snapshot.volume_left = 55;
	snapshot.volume_right = 44;
	g_strlcpy(snapshot.title, title, sizeof (snapshot.title));
	xmms_ctrl_v2_playback_snapshot_encode(&snapshot, payload);
	g_assert_true(xmms_ctrl_v2_send_frame(fd, &event, payload,
					      sizeof (payload)));
}

static void send_position_event(gint fd, guint64 revision,
				guint64 playback_id, guint32 time_ms)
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

static void send_shutdown_event(gint fd)
{
	XmmsCtrlShutdownEvent shutdown = {
		XMMS_CTRL_SHUTDOWN_INTENTIONAL, 0
	};
	XmmsCtrlV2FrameHeader event = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_EVENT,
		0, 0, CMD_SHUTDOWN_EVENT, XMMS_CTRL_SHUTDOWN_EVENT_SIZE
	};
	guint8 payload[XMMS_CTRL_SHUTDOWN_EVENT_SIZE];

	xmms_ctrl_v2_shutdown_event_encode(&shutdown, payload);
	g_assert_true(xmms_ctrl_v2_send_frame(fd, &event, payload,
					      sizeof (payload)));
}

static gpointer test_server_main(gpointer data)
{
	WmxTestServer *server = data;
	XmmsCtrlV2Reader reader;

	if (server->script == WMX_SCRIPT_LEGACY)
	{
		while (!g_atomic_int_get(&server->stop))
		{
			struct pollfd pfd = { server->listen_fd, POLLIN, 0 };

			if (poll(&pfd, 1, 20) <= 0)
				continue;
			{
				gint fd = accept(server->listen_fd, NULL, NULL);
				ClientPktHeader hdr;
				gpointer payload = NULL;

				if (fd < 0)
					continue;
				g_mutex_lock(&server->lock);
				server->accepts++;
				g_mutex_unlock(&server->lock);
				g_assert_true(xmms_ctrl_recv_request_timeout(
					fd, &hdr, &payload, 2000));
				g_free(payload);
				g_assert_true(xmms_ctrl_send_ack(fd));
				close(fd);
				break;
			}
		}
		return NULL;
	}

	{
		gint fd = accept(server->listen_fd, NULL, NULL);
		guint8 instance[XMMS_CTRL_INSTANCE_ID_SIZE];

		g_assert_cmpint(fd, >=, 0);
		g_mutex_lock(&server->lock);
		server->accepts++;
		g_mutex_unlock(&server->lock);
		xmms_ctrl_v2_generate_instance_id(instance);
		memcpy(server->first_instance, instance,
		       sizeof (instance));
		xmms_ctrl_v2_reader_init(&reader);
		if (server->script == WMX_SCRIPT_UNSUPPORTED)
		{
			test_server_start_connection(server, &fd, instance,
						     XMMS_CTRL_V2_CAP_PING);
			close(fd);
			xmms_ctrl_v2_reader_clear(&reader);
			return NULL;
		}
		test_server_start_connection(server, &fd, instance,
					     XMMS_CTRL_V2_CAP_PING |
					     XMMS_CTRL_V2_CAP_SUBSCRIPTIONS);
		server_subscribe_reply(fd, &reader, 1, 1, 10,
				       XMMS_CTRL_PLAYBACK_PLAYING, "Initial");
		switch (server->script)
		{
		case WMX_SCRIPT_UPDATE:
			g_usleep(50000);
			send_snapshot_event(fd, 2, 1, 10,
					    XMMS_CTRL_PLAYBACK_PAUSED, "Second");
			send_position_event(fd, 2, 10, 250);
			break;
		case WMX_SCRIPT_REPLACEMENT:
			g_usleep(50000);
			close(fd);
			fd = accept(server->listen_fd, NULL, NULL);
			g_assert_cmpint(fd, >=, 0);
			g_mutex_lock(&server->lock);
			server->accepts++;
			g_mutex_unlock(&server->lock);
			xmms_ctrl_v2_generate_instance_id(instance);
			g_assert_true(memcmp(instance, server->first_instance,
					     sizeof (instance)) != 0);
			xmms_ctrl_v2_reader_clear(&reader);
			xmms_ctrl_v2_reader_init(&reader);
			test_server_start_connection(
				server, &fd, instance,
				XMMS_CTRL_V2_CAP_PING |
				XMMS_CTRL_V2_CAP_SUBSCRIPTIONS);
			server_subscribe_reply(fd, &reader, 2, 1, 20,
					       XMMS_CTRL_PLAYBACK_PLAYING,
					       "Replacement");
			break;
		case WMX_SCRIPT_SHUTDOWN:
			g_usleep(50000);
			send_shutdown_event(fd);
			break;
		default:
			break;
		}
		if (server->script == WMX_SCRIPT_SHUTDOWN)
		{
			close(fd);
			for (;;)
			{
				struct pollfd pfd = {
					server->listen_fd, POLLIN, 0
				};

				if (g_atomic_int_get(&server->stop))
					break;
				if (poll(&pfd, 1, 20) > 0)
				{
					gint extra = accept(server->listen_fd,
							    NULL, NULL);

					if (extra >= 0)
					{
						g_mutex_lock(&server->lock);
						server->accepts++;
						g_mutex_unlock(&server->lock);
						close(extra);
					}
				}
			}
		}
		else
		{
			while (!g_atomic_int_get(&server->stop))
				g_usleep(10000);
			close(fd);
		}
	}
	xmms_ctrl_v2_reader_clear(&reader);
	return NULL;
}

static void test_server_start(WmxTestServer *server, WmxScript script)
{
	memset(server, 0, sizeof (*server));
	server->script = script;
	server->session = subscription_session();
	g_mutex_init(&server->lock);
	server->listen_fd = subscription_listen(server->session,
					       &server->address);
	server->thread = g_thread_new("wmx-test-server", test_server_main,
				      server);
}

static void test_server_stop(WmxTestServer *server)
{
	g_atomic_int_set(&server->stop, 1);
	g_thread_join(server->thread);
	close(server->listen_fd);
	g_unlink(server->address.sun_path);
	g_mutex_clear(&server->lock);
}

static void test_subscribed_updates(void)
{
	WmxTestServer server;
	WmxPlaybackClient *client;
	WmxPlaybackState state;
	gint64 deadline;

	test_server_start(&server, WMX_SCRIPT_UPDATE);
	client = wmx_playback_client_new(server.session);
	g_assert_cmpint(wmx_playback_client_update(client, 2000, &state), ==,
			WMX_PLAYBACK_MODE_SUBSCRIBED);
	g_assert_cmpstr(state.title, ==, "Initial");
	g_assert_true(state.playing);
	g_assert_false(state.paused);
	g_assert_cmpint(state.volume_left, ==, 0);
	g_assert_cmpint(state.volume_right, ==, 0);
	g_assert_cmpint(state.playlist_pos, ==, 0);
	deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
	while (g_get_monotonic_time() < deadline)
	{
		if (wmx_playback_client_update(client, 100, &state) !=
		    WMX_PLAYBACK_MODE_SUBSCRIBED)
			break;
		if (g_strcmp0(state.title, "Second") == 0 &&
		    state.time_ms == 250)
			break;
	}
	g_assert_cmpstr(state.title, ==, "Second");
	g_assert_true(state.playing);
	g_assert_true(state.paused);
	g_assert_cmpint(state.volume_left, ==, 55);
	g_assert_cmpint(state.time_ms, ==, 250);
	g_assert_cmpuint(state.playback_id, ==, 10);
	wmx_playback_client_free(client);
	test_server_stop(&server);
}

static void test_v1_and_unsupported_fallback(void)
{
	WmxTestServer server;
	WmxPlaybackClient *client;
	WmxPlaybackState state;

	test_server_start(&server, WMX_SCRIPT_LEGACY);
	client = wmx_playback_client_new(server.session);
	g_assert_cmpint(wmx_playback_client_update(client, 2000, &state), ==,
			WMX_PLAYBACK_MODE_FALLBACK);
	g_assert_cmpint(wmx_playback_client_update(client, 100, &state), ==,
			WMX_PLAYBACK_MODE_FALLBACK);
	g_assert_cmpint(server.accepts, ==, 1);
	wmx_playback_client_free(client);
	test_server_stop(&server);

	test_server_start(&server, WMX_SCRIPT_UNSUPPORTED);
	client = wmx_playback_client_new(server.session);
	g_assert_cmpint(wmx_playback_client_update(client, 2000, &state), ==,
			WMX_PLAYBACK_MODE_FALLBACK);
	g_assert_cmpint(server.accepts, ==, 1);
	wmx_playback_client_free(client);
	test_server_stop(&server);
}

static void test_replacement_core(void)
{
	WmxTestServer server;
	WmxPlaybackClient *client;
	WmxPlaybackState state;
	guint64 first_generation;

	test_server_start(&server, WMX_SCRIPT_REPLACEMENT);
	client = wmx_playback_client_new(server.session);
	g_assert_cmpint(wmx_playback_client_update(client, 2000, &state), ==,
			WMX_PLAYBACK_MODE_SUBSCRIBED);
	g_assert_cmpstr(state.title, ==, "Initial");
	g_assert_false(state.replaced);
	first_generation = state.generation;
	g_assert_cmpint(wmx_playback_client_update(client, 3000, &state), ==,
			WMX_PLAYBACK_MODE_SUBSCRIBED);
	g_assert_cmpstr(state.title, ==, "Replacement");
	g_assert_true(state.replaced);
	g_assert_cmpuint(state.generation, >, first_generation);
	wmx_playback_client_free(client);
	test_server_stop(&server);
}

static void test_intentional_exit_stops_reconnect(void)
{
	WmxTestServer server;
	WmxPlaybackClient *client;
	WmxPlaybackState state;
	gint64 deadline;
	gboolean saw_shutdown = FALSE;

	test_server_start(&server, WMX_SCRIPT_SHUTDOWN);
	client = wmx_playback_client_new(server.session);
	g_assert_cmpint(wmx_playback_client_update(client, 2000, &state), ==,
			WMX_PLAYBACK_MODE_SUBSCRIBED);
	deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
	while (g_get_monotonic_time() < deadline)
	{
		WmxPlaybackMode mode = wmx_playback_client_update(
			client, 200, &state);

		if (state.shutdown)
			saw_shutdown = TRUE;
		if (mode == WMX_PLAYBACK_MODE_FALLBACK && saw_shutdown)
			break;
	}
	g_assert_true(saw_shutdown);
	g_assert_cmpint(wmx_playback_client_update(client, 100, &state), ==,
			WMX_PLAYBACK_MODE_FALLBACK);
	g_assert_cmpint(server.accepts, ==, 1);
	wmx_playback_client_free(client);
	test_server_stop(&server);
}

void register_wmxmms_playback_tests(void);
void register_wmxmms_playback_tests(void)
{
	g_test_add_func("/wmxmms/playback-subscribed-updates",
			test_subscribed_updates);
	g_test_add_func("/wmxmms/playback-v1-and-unsupported-fallback",
			test_v1_and_unsupported_fallback);
	g_test_add_func("/wmxmms/playback-replacement-core",
			test_replacement_core);
	g_test_add_func("/wmxmms/playback-intentional-exit",
			test_intentional_exit_stops_reconnect);
}

int main(int argc, char **argv)
{
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_test_init(&argc, &argv, NULL);
	register_wmxmms_playback_tests();
	return g_test_run();
}
