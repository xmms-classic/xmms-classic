/* Plugin state watch: follows the v2 notification stream, recovers on a
 * revision gap, and reports fallback for legacy or unsupported cores so
 * Preferences keeps polling. */
#include "test-ctrlserver-subscriptions.h"

#include "prefs/prefs_plugin_watch.h"

typedef enum
{
	WATCH_SCRIPT_STREAM,
	WATCH_SCRIPT_GAP,
	WATCH_SCRIPT_BURST,
	WATCH_SCRIPT_OLD_V2,
	WATCH_SCRIPT_LEGACY,
	WATCH_SCRIPT_UNSUPPORTED
}
WatchScriptMode;

typedef struct
{
	gint session;
	gint listen_fd;
	struct sockaddr_un address;
	GThread *thread;
	gint stop;
	WatchScriptMode mode;
	volatile gint burst_sent;
	guint8 instance_id[XMMS_CTRL_INSTANCE_ID_SIZE];
}
WatchServer;

static gint state_calls;
static gint mode_calls;
static gboolean last_subscribed;
static guint64 last_revision;
static guint16 last_flags;
static gboolean last_resync;
static gchar last_identity[64];
static guint64 revisions[4];
static gboolean resyncs[4];

static gint accept_until(gint listen_fd, gint *stop)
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

static void hold_until(gint fd, gint *stop)
{
	while (!g_atomic_int_get(stop))
	{
		struct pollfd pfd = { fd, POLLIN, 0 };

		if (poll(&pfd, 1, 20) > 0 &&
		    (pfd.revents & (POLLHUP | POLLERR)))
			break;
	}
}

static gboolean exact_identity(const gchar *identity)
{
	return identity && strcmp(identity, "only.so") == 0;
}

static const gchar *watch_identity(void)
{
	return "only.so";
}

static GByteArray *plugin_state_payload(guint64 revision, guint16 flags)
{
	const gchar *identity = watch_identity();
	gsize identity_length = strlen(identity) + 1;
	guint8 header[XMMS_CTRL_PLUGIN_STATE_HEADER_SIZE];
	XmmsCtrlPluginStateEntry entry;
	guint8 encoded[XMMS_CTRL_PLUGIN_STATE_ENTRY_SIZE];
	GByteArray *payload = g_byte_array_new();

	xmms_ctrl_plugin_state_header_encode(
		XMMS_CTRL_PLUGIN_STATE_MAGIC, 1, revision, header);
	g_byte_array_append(payload, header, sizeof (header));
	entry.category = XMMS_CTRL_PLUGIN_GENERAL;
	entry.flags = flags;
	entry.identity_length = (guint16) identity_length;
	entry.reserved = 0;
	xmms_ctrl_plugin_state_entry_encode(&entry, encoded);
	g_byte_array_append(payload, encoded, sizeof (encoded));
	g_byte_array_append(payload, (const guint8 *) identity,
			    identity_length);
	return payload;
}

static void send_plugin_frame(gint fd, guint8 type, guint32 request_id,
			      guint32 command, guint64 revision,
			      guint16 flags)
{
	XmmsCtrlV2FrameHeader header = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, type, 0, request_id, command,
		0
	};
	GByteArray *payload = plugin_state_payload(revision, flags);

	header.length = payload->len;
	g_assert_true(xmms_ctrl_v2_send_frame(fd, &header, payload->data,
					      payload->len));
	g_byte_array_free(payload, TRUE);
}

static void watch_plugin_snapshot_reply(gint fd, guint32 request_id,
					guint32 command, guint64 revision,
					guint16 flags)
{
	send_plugin_frame(fd, XMMS_CTRL_V2_FRAME_REPLY, request_id, command,
			  revision, flags);
}

static void watch_plugin_event(gint fd, guint64 revision, guint16 flags)
{
	send_plugin_frame(fd, XMMS_CTRL_V2_FRAME_EVENT, 0, CMD_PLUGIN_STATE,
			  revision, flags);
}

static void accept_subscribe_plugin_snapshot(gint fd,
					     XmmsCtrlV2Reader *reader,
					     guint64 revision, guint16 flags)
{
	XmmsCtrlV2FrameHeader header;
	gpointer data = NULL;

	g_assert_true(subscription_read_request(fd, reader, &header, &data));
	g_assert_cmpuint(header.command, ==, CMD_SUBSCRIBE);
	g_free(data);
	data = NULL;
	subscription_snapshot_send(fd, header.request_id, header.command,
				   1, 0, 10, "");
	g_assert_true(subscription_read_request(fd, reader, &header, &data));
	g_assert_cmpuint(header.command, ==, CMD_PLUGIN_STATE_SNAPSHOT);
	g_free(data);
	watch_plugin_snapshot_reply(fd, header.request_id, header.command,
				    revision, flags);
}

static void watch_script_stream(gint fd, WatchServer *server)
{
	XmmsCtrlV2Reader reader;

	subscription_server_handshake(fd, server->instance_id,
				      XMMS_CTRL_V2_CAP_PING |
				      XMMS_CTRL_V2_CAP_SUBSCRIPTIONS |
				      XMMS_CTRL_V2_CAP_PLUGIN_STATE);
	xmms_ctrl_v2_reader_init(&reader);
	accept_subscribe_plugin_snapshot(fd, &reader, 1, 0);
	watch_plugin_event(fd, 2,
			   XMMS_CTRL_PLUGIN_ENABLED |
			   XMMS_CTRL_PLUGIN_CONFIGURABLE);
	hold_until(fd, &server->stop);
	xmms_ctrl_v2_reader_clear(&reader);
	close(fd);
}

static void watch_script_gap(gint fd, WatchServer *server)
{
	XmmsCtrlV2Reader reader;
	XmmsCtrlV2FrameHeader header;
	gpointer data = NULL;

	subscription_server_handshake(fd, server->instance_id,
				      XMMS_CTRL_V2_CAP_PING |
				      XMMS_CTRL_V2_CAP_SUBSCRIPTIONS |
				      XMMS_CTRL_V2_CAP_PLUGIN_STATE);
	xmms_ctrl_v2_reader_init(&reader);
	accept_subscribe_plugin_snapshot(fd, &reader, 1, 0);
	watch_plugin_event(fd, 3, XMMS_CTRL_PLUGIN_ENABLED |
			   XMMS_CTRL_PLUGIN_ABOUTABLE);
	g_assert_true(subscription_read_request(fd, &reader, &header, &data));
	g_assert_cmpuint(header.command, ==, CMD_PLUGIN_STATE_SNAPSHOT);
	g_free(data);
	watch_plugin_snapshot_reply(fd, header.request_id, header.command,
				    3, XMMS_CTRL_PLUGIN_ENABLED |
				    XMMS_CTRL_PLUGIN_ABOUTABLE);
	hold_until(fd, &server->stop);
	xmms_ctrl_v2_reader_clear(&reader);
	close(fd);
}

static void watch_script_burst(gint fd, WatchServer *server)
{
	XmmsCtrlV2Reader reader;
	gint i;

	subscription_server_handshake(fd, server->instance_id,
				      XMMS_CTRL_V2_CAP_PING |
				      XMMS_CTRL_V2_CAP_SUBSCRIPTIONS |
				      XMMS_CTRL_V2_CAP_PLUGIN_STATE);
	xmms_ctrl_v2_reader_init(&reader);
	accept_subscribe_plugin_snapshot(fd, &reader, 1, 0);
	for (i = 0; i < 100; i++)
		watch_plugin_event(fd, (guint64) (i + 2),
				   XMMS_CTRL_PLUGIN_ENABLED);
	g_atomic_int_set(&server->burst_sent, 1);
	hold_until(fd, &server->stop);
	xmms_ctrl_v2_reader_clear(&reader);
	close(fd);
}

static gpointer watch_script_thread(gpointer user_data)
{
	WatchServer *server = user_data;

	for (;;)
	{
		gint fd = accept_until(server->listen_fd, &server->stop);

		if (fd < 0)
			break;
		switch (server->mode)
		{
		case WATCH_SCRIPT_STREAM:
			watch_script_stream(fd, server);
			break;
		case WATCH_SCRIPT_GAP:
			watch_script_gap(fd, server);
			break;
		case WATCH_SCRIPT_BURST:
			watch_script_burst(fd, server);
			break;
		case WATCH_SCRIPT_OLD_V2:
			subscription_server_handshake(
				fd, server->instance_id,
				XMMS_CTRL_V2_CAP_PING |
				XMMS_CTRL_V2_CAP_SUBSCRIPTIONS);
			close(fd);
			break;
		case WATCH_SCRIPT_LEGACY:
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
		case WATCH_SCRIPT_UNSUPPORTED:
			subscription_server_handshake(
				fd, server->instance_id,
				XMMS_CTRL_V2_CAP_PING);
			close(fd);
			break;
		}
		if (server->mode != WATCH_SCRIPT_LEGACY &&
		    server->mode != WATCH_SCRIPT_UNSUPPORTED &&
		    server->mode != WATCH_SCRIPT_OLD_V2)
			break;
	}
	return NULL;
}

static void watch_server_start(WatchServer *server, WatchScriptMode mode)
{
	memset(server, 0, sizeof (*server));
	server->mode = mode;
	server->session = subscription_session();
	xmms_ctrl_v2_generate_instance_id(server->instance_id);
	server->listen_fd = subscription_listen(server->session,
					       &server->address);
	server->thread = g_thread_new("watch-script", watch_script_thread,
				      server);
}

static void watch_server_stop(WatchServer *server)
{
	g_atomic_int_set(&server->stop, 1);
	g_thread_join(server->thread);
	close(server->listen_fd);
	g_unlink(server->address.sun_path);
}

static void reset_watch_state(void)
{
	state_calls = 0;
	mode_calls = 0;
	last_subscribed = TRUE;
	last_revision = 0;
	last_flags = 0;
	last_resync = FALSE;
	last_identity[0] = '\0';
	memset(revisions, 0, sizeof (revisions));
	memset(resyncs, 0, sizeof (resyncs));
}

static void watch_state(const XmmsCtrlPluginStateSnapshot *state, gboolean resync,
			gpointer data)
{
	XmmsCtrlPluginStateItem *item;
	(void) data;

	if (state_calls < (gint) G_N_ELEMENTS(revisions))
	{
		revisions[state_calls] = state->revision;
		resyncs[state_calls] = resync;
	}
	state_calls++;
	last_revision = state->revision;
	last_resync = resync;
	if (state->items && state->items->len > 0)
	{
		item = g_ptr_array_index(state->items, 0);
		last_flags = item->flags;
		g_strlcpy(last_identity, item->identity,
			  sizeof (last_identity));
	}
}

static void watch_mode(gboolean subscribed, gpointer data)
{
	(void) data;
	mode_calls++;
	last_subscribed = subscribed;
}

static gboolean wait_for_state(gint target)
{
	gint64 deadline = g_get_monotonic_time() + 3 * G_TIME_SPAN_SECOND;

	while (state_calls < target && g_get_monotonic_time() < deadline)
	{
		g_main_context_iteration(NULL, FALSE);
		g_usleep(1000);
	}
	return state_calls >= target;
}

static gboolean wait_for_mode(void)
{
	gint64 deadline = g_get_monotonic_time() + 3 * G_TIME_SPAN_SECOND;

	while (mode_calls == 0 && g_get_monotonic_time() < deadline)
	{
		g_main_context_iteration(NULL, FALSE);
		g_usleep(1000);
	}
	return mode_calls > 0;
}

static void test_watch_stream_and_state(void)
{
	WatchServer server;
	PrefsPluginWatch *watch;

	reset_watch_state();
	watch_server_start(&server, WATCH_SCRIPT_STREAM);
	watch = prefs_plugin_watch_new(server.session, watch_state, watch_mode,
				       NULL);
	g_assert_nonnull(watch);
	g_assert_true(wait_for_state(2));
	g_assert_cmpint(mode_calls, ==, 1);
	g_assert_true(last_subscribed);
	g_assert_cmpuint(revisions[0], ==, 1);
	g_assert_cmpuint(revisions[1], ==, 2);
	g_assert_false(resyncs[0]);
	g_assert_false(resyncs[1]);
	g_assert_cmpuint(last_flags, ==,
			 XMMS_CTRL_PLUGIN_ENABLED |
			 XMMS_CTRL_PLUGIN_CONFIGURABLE);
	g_assert_true(exact_identity(last_identity));
	prefs_plugin_watch_free(watch);
	watch_server_stop(&server);
}

static void test_watch_revision_gap_resync(void)
{
	WatchServer server;
	PrefsPluginWatch *watch;

	reset_watch_state();
	watch_server_start(&server, WATCH_SCRIPT_GAP);
	watch = prefs_plugin_watch_new(server.session, watch_state, watch_mode,
				       NULL);
	g_assert_nonnull(watch);
	g_assert_true(wait_for_state(2));
	g_assert_cmpuint(revisions[0], ==, 1);
	g_assert_false(resyncs[0]);
	g_assert_cmpuint(revisions[1], ==, 3);
	g_assert_true(resyncs[1]);
	g_assert_cmpuint(last_flags, ==,
			 XMMS_CTRL_PLUGIN_ENABLED |
			 XMMS_CTRL_PLUGIN_ABOUTABLE);
	prefs_plugin_watch_free(watch);
	watch_server_stop(&server);
}

static void test_watch_burst_keeps_mode(void)
{
	WatchServer server;
	PrefsPluginWatch *watch;

	reset_watch_state();
	watch_server_start(&server, WATCH_SCRIPT_BURST);
	watch = prefs_plugin_watch_new(server.session, watch_state, watch_mode,
				       NULL);
	g_assert_nonnull(watch);
	while (!g_atomic_int_get(&server.burst_sent))
		g_usleep(1000);
	g_usleep(500000);
	g_assert_true(wait_for_state(15));
	g_assert_cmpint(mode_calls, ==, 1);
	g_assert_true(last_subscribed);
	g_assert_cmpint(state_calls, ==, 15);
	g_assert_cmpuint(last_revision, ==, 101);
	prefs_plugin_watch_free(watch);
	watch_server_stop(&server);
}

static void check_fallback(WatchScriptMode mode)
{
	WatchServer server;
	PrefsPluginWatch *watch;

	reset_watch_state();
	last_subscribed = TRUE;
	watch_server_start(&server, mode);
	watch = prefs_plugin_watch_new(server.session, watch_state, watch_mode,
				       NULL);
	g_assert_nonnull(watch);
	g_assert_true(wait_for_mode());
	g_assert_cmpint(mode_calls, ==, 1);
	g_assert_false(last_subscribed);
	g_assert_cmpint(state_calls, ==, 0);
	prefs_plugin_watch_free(watch);
	watch_server_stop(&server);
}

static void test_watch_legacy_fallback(void)
{
	check_fallback(WATCH_SCRIPT_LEGACY);
}

static void test_watch_old_v2_fallback(void)
{
	check_fallback(WATCH_SCRIPT_OLD_V2);
}

static void test_watch_unsupported_fallback(void)
{
	check_fallback(WATCH_SCRIPT_UNSUPPORTED);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/prefs-plugin-watch/stream-and-state",
			test_watch_stream_and_state);
	g_test_add_func("/prefs-plugin-watch/revision-gap-resync",
			test_watch_revision_gap_resync);
	g_test_add_func("/prefs-plugin-watch/burst-keeps-mode",
			test_watch_burst_keeps_mode);
	g_test_add_func("/prefs-plugin-watch/legacy-fallback",
			test_watch_legacy_fallback);
	g_test_add_func("/prefs-plugin-watch/old-v2-fallback",
			test_watch_old_v2_fallback);
	g_test_add_func("/prefs-plugin-watch/unsupported-fallback",
			test_watch_unsupported_fallback);
	return g_test_run();
}
