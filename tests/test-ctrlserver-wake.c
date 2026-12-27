#include "test-ctrlserver-wake.h"

static void test_wake_owner_context(void)
{
	WakeHarness harness;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gint fd;

	wake_start(&harness);
	fd = wake_connect(&harness);
	send_request(fd, CMD_PLAY, NULL, 0);
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, 1, 2000));
	recv_reply(fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(reply);
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 0);
	g_assert_true(wake_pump_until(&harness, 1, 2000));
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 1);
	g_assert_cmpuint(wake_action_at(&harness, 0)->command, ==, CMD_PLAY);
	g_mutex_lock(&harness.lock);
	{
		GThread *owner = g_thread_self();

		g_assert_true(harness.action_thread == owner);
	}
	g_mutex_unlock(&harness.lock);
	g_assert_true(ctrl_test_wait_for_peer_close(fd, 2000));
	close(fd);
	wake_stop(&harness);
}

static void test_owner_edits_ordered(void)
{
	const gchar first[] = "first.mp3";
	const gchar second[] = "second.mp3";
	guint32 position = 0;
	WakeHarness harness;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gint fds[4];
	guint i;

	wake_start(&harness);
	for (i = 0; i < 4; i++)
		fds[i] = wake_connect(&harness);
	send_request(fds[0], CMD_PLAYLIST_CLEAR, NULL, 0);
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, 1, 2000));
	send_request(fds[1], CMD_PLAYLIST_ADD_URL_STRING, first,
		     sizeof (first));
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, 2, 2000));
	send_request(fds[2], CMD_PLAYLIST_ADD_URL_STRING, second,
		     sizeof (second));
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, 3, 2000));
	send_request(fds[3], CMD_PLAYLIST_DELETE, &position,
		     sizeof (position));
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, 4, 2000));
	for (i = 0; i < 4; i++)
		assert_no_bytes(fds[i]);
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 0);
	g_assert_true(wake_pump_until(&harness, 4, 2000));
	g_assert_cmpuint(wake_action_at(&harness, 0)->command, ==,
			 CMD_PLAYLIST_CLEAR);
	g_assert_cmpuint(wake_action_at(&harness, 1)->command, ==,
			 CMD_PLAYLIST_ADD_URL_STRING);
	g_assert_cmpstr(wake_action_at(&harness, 1)->payload, ==, first);
	g_assert_cmpuint(wake_action_at(&harness, 2)->command, ==,
			 CMD_PLAYLIST_ADD_URL_STRING);
	g_assert_cmpstr(wake_action_at(&harness, 2)->payload, ==, second);
	g_assert_cmpuint(wake_action_at(&harness, 3)->command, ==,
			 CMD_PLAYLIST_DELETE);
	g_mutex_lock(&harness.lock);
	{
		GThread *owner = g_thread_self();

		g_assert_true(harness.action_thread == owner);
	}
	g_mutex_unlock(&harness.lock);
	for (i = 0; i < 4; i++)
	{
		recv_reply(fds[i], &hdr, &reply);
		g_assert_cmpuint(hdr.data_length, ==, 0);
		g_assert_null(reply);
		g_assert_true(ctrl_test_wait_for_peer_close(fds[i], 2000));
		close(fds[i]);
	}
	wake_stop(&harness);
}

typedef struct
{
	WakeHarness *harness;
	gboolean acked;
	gint fd;
}
SecondSender;

static gpointer second_sender_main(gpointer data)
{
	SecondSender *sender = data;
	ServerPktHeader hdr;
	gpointer reply = NULL;

	g_mutex_lock(&sender->harness->lock);
	while (!sender->harness->entered)
		g_cond_wait(&sender->harness->cond, &sender->harness->lock);
	g_mutex_unlock(&sender->harness->lock);
	sender->fd = wake_connect(sender->harness);
	ctrl_test_set_recv_timeout(sender->fd, 500);
	send_request(sender->fd, CMD_PLAY, NULL, 0);
	if (xmms_ctrl_recv_reply(sender->fd, &hdr, &reply) &&
	    hdr.data_length == 0 && !reply)
		sender->acked = TRUE;
	g_free(reply);
	g_mutex_lock(&sender->harness->lock);
	sender->harness->block_actions = FALSE;
	g_cond_broadcast(&sender->harness->cond);
	g_mutex_unlock(&sender->harness->lock);
	return NULL;
}

static void test_dispatch_lock_released(void)
{
	WakeHarness harness;
	SecondSender sender;
	GThread *thread;
	gint fd;

	wake_start(&harness);
	g_mutex_lock(&harness.lock);
	harness.block_actions = TRUE;
	g_mutex_unlock(&harness.lock);
	fd = wake_connect(&harness);
	send_request(fd, CMD_PLAY, NULL, 0);
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, 1, 2000));
	memset(&sender, 0, sizeof (sender));
	sender.harness = &harness;
	sender.fd = -1;
	thread = g_thread_new("ctrl-wake-sender", second_sender_main, &sender);
	g_thread_ref(thread);
	g_main_context_iteration(harness.context, FALSE);
	g_thread_join(thread);
	g_thread_unref(thread);
	g_assert_true(sender.acked);
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_SERVED), ==, 2);
	g_assert_true(wake_pump_until(&harness, 2, 2000));
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 2);
	g_assert_cmpuint(wake_action_at(&harness, 0)->command, ==, CMD_PLAY);
	g_assert_cmpuint(wake_action_at(&harness, 1)->command, ==, CMD_PLAY);
	close(sender.fd);
	close(fd);
	wake_stop(&harness);
}

typedef struct
{
	gboolean ran;
}
InputMarker;

static gboolean input_marker_cb(gpointer data)
{
	InputMarker *marker = data;

	marker->ran = TRUE;
	return G_SOURCE_REMOVE;
}

static void test_dispatch_bounded_yield(void)
{
	InputMarker marker = { 0 };
	WakeHarness harness;
	GSource *input;
	gint fds[3];
	guint i;

	wake_start(&harness);
	g_mutex_lock(&harness.lock);
	harness.action_delay_ms = 20;
	g_mutex_unlock(&harness.lock);
	for (i = 0; i < 3; i++)
	{
		fds[i] = wake_connect(&harness);
		send_request(fds[i], CMD_PLAY, NULL, 0);
		g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED,
					i + 1, 2000));
	}
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 0);
	g_main_context_iteration(harness.context, FALSE);
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 1);
	input = g_idle_source_new();
	g_source_set_priority(input, G_PRIORITY_DEFAULT);
	g_source_set_callback(input, input_marker_cb, &marker, NULL);
	g_source_attach(input, harness.context);
	g_source_unref(input);
	g_main_context_iteration(harness.context, FALSE);
	g_assert_true(marker.ran);
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 1);
	g_assert_true(wake_pump_until(&harness, 3, 2000));
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 3);
	for (i = 0; i < 3; i++)
		close(fds[i]);
	wake_stop(&harness);
}

static void test_startup_plugin_no_self_wait(void)
{
	const gchar playlist[] = "queued.mp3";
	XmmsCtrlCategoryRequest request = { XMMS_CTRL_PLUGIN_VIS, 0 };
	WakeHarness harness;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	guint32 count = 0;
	gint edit_fd, ping_fd, plugin_fd;

	wake_start(&harness);
	edit_fd = wake_connect(&harness);
	send_request(edit_fd, CMD_PLAYLIST_ADD_URL_STRING, playlist,
		     sizeof (playlist));
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, 1, 2000));
	ping_fd = wake_connect(&harness);
	send_request(ping_fd, CMD_PING, NULL, 0);
	recv_reply(ping_fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(reply);
	plugin_fd = wake_connect(&harness);
	send_request(plugin_fd, CMD_PLUGIN_LIST, &request, sizeof (request));
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, 3, 2000));
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_INLINE), ==, 1);
	assert_no_bytes(edit_fd);
	assert_no_bytes(plugin_fd);
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 0);
	g_assert_true(wake_pump_until(&harness, 1, 2000));
	g_assert_cmpuint(wake_action_at(&harness, 0)->command, ==,
			 CMD_PLAYLIST_ADD_URL_STRING);
	recv_reply(edit_fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(reply);
	recv_reply(plugin_fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, sizeof (count));
	memcpy(&count, reply, sizeof (count));
	g_assert_cmpuint(count, ==, 0);
	g_free(reply);
	close(edit_fd);
	close(ping_fd);
	close(plugin_fd);
	wake_stop(&harness);
}

static void test_owner_self_command_no_wait(void)
{
	WakeHarness harness;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gint fd;

	wake_start(&harness);
	g_mutex_lock(&harness.lock);
	harness.self_command = CMD_PLAY;
	g_mutex_unlock(&harness.lock);
	fd = wake_connect(&harness);
	send_request(fd, CMD_STOP, NULL, 0);
	recv_reply(fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(reply);
	g_assert_true(wake_pump_until(&harness, 2, 2000));
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 2);
	g_assert_cmpuint(wake_action_at(&harness, 0)->command, ==, CMD_STOP);
	g_assert_cmpuint(wake_action_at(&harness, 1)->command, ==, CMD_PLAY);
	g_mutex_lock(&harness.lock);
	g_assert_true(harness.self_ok);
	g_mutex_unlock(&harness.lock);
	close(fd);
	wake_stop(&harness);
}

static void test_mixed_flood_shutdown(void)
{
	const gchar playlist[] = "flood.mp3";
	WakeHarness harness;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gint fds[10];
	guint sent = 0;
	guint i;
	gint64 deadline;

	wake_start(&harness);
	for (i = 0; i < 6; i++)
	{
		fds[sent] = wake_connect(&harness);
		send_request(fds[sent], CMD_PLAY, NULL, 0);
		g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED,
					sent + 1, 2000));
		sent++;
	}
	fds[sent] = wake_connect(&harness);
	send_request(fds[sent], CMD_PLAYLIST_ADD_URL_STRING, playlist,
		     sizeof (playlist));
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, sent + 1, 2000));
	sent++;
	fds[sent] = wake_connect(&harness);
	send_request(fds[sent], CMD_PING, NULL, 0);
	recv_reply(fds[sent], &hdr, &reply);
	g_assert_null(reply);
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, sent + 1, 2000));
	sent++;
	fds[sent] = wake_connect(&harness);
	send_request(fds[sent], CMD_QUIT, NULL, 0);
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, sent + 1, 2000));
	sent++;
	fds[sent] = wake_connect(&harness);
	send_request(fds[sent], CMD_PLAY, NULL, 0);
	g_assert_true(wake_wait(&harness, WAKE_COUNT_SERVED, sent + 1, 2000));
	sent++;
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_INLINE), ==, 1);
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 0);
	deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
	while (wake_count(&harness, WAKE_COUNT_QUITS) < 1 &&
	       g_get_monotonic_time() < deadline)
		g_main_context_iteration(harness.context, FALSE);
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_QUITS), ==, 1);
	g_assert_cmpuint(wake_count(&harness, WAKE_COUNT_ACTIONS), ==, 8);
	g_assert_cmpuint(wake_action_at(&harness, 0)->command, ==, CMD_PLAY);
	g_assert_cmpuint(wake_action_at(&harness, 5)->command, ==, CMD_PLAY);
	g_assert_cmpuint(wake_action_at(&harness, 6)->command, ==,
			 CMD_PLAYLIST_ADD_URL_STRING);
	g_assert_cmpstr(wake_action_at(&harness, 6)->payload, ==, playlist);
	g_assert_cmpuint(wake_action_at(&harness, 7)->command, ==, CMD_QUIT);
	g_assert_null(wake_action_at(&harness, 8));
	for (i = 0; i < sent; i++)
		close(fds[i]);
	wake_stop(&harness);
}

void register_ctrlserver_wake_tests(void)
{
	g_test_add_func("/ctrlserver/wake-owner-context",
			test_wake_owner_context);
	g_test_add_func("/ctrlserver/owner-edits-ordered",
			test_owner_edits_ordered);
	g_test_add_func("/ctrlserver/dispatch-lock-released",
			test_dispatch_lock_released);
	g_test_add_func("/ctrlserver/dispatch-bounded-yield",
			test_dispatch_bounded_yield);
	g_test_add_func("/ctrlserver/owner-self-command-no-wait",
			test_owner_self_command_no_wait);
	g_test_add_func("/ctrlserver/startup-plugin-no-self-wait",
			test_startup_plugin_no_self_wait);
	g_test_add_func("/ctrlserver/mixed-flood-shutdown",
			test_mixed_flood_shutdown);
}
