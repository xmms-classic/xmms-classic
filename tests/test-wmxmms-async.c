#include <glib.h>
#include <signal.h>
#include <string.h>

#include "test-ctrlserver-subscriptions.h"
#include "wmx-fake-server.h"
#include "wmxmms/async_client.h"

enum
{
	WAIT_SUBSCRIBED_INITIAL,
	WAIT_POSITION_400,
	WAIT_POSITION_199,
	WAIT_LEGACY_INITIAL,
	WAIT_POSITION_900,
	WAIT_NOT_RUNNING
};

static gboolean wait_state(WmxAsyncClient *client, gint kind)
{
	WmxClientState state;
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (g_get_monotonic_time() < deadline)
	{
		wmx_async_client_get_state(client, &state);
		if (kind == WAIT_SUBSCRIBED_INITIAL && state.running &&
		    state.mode == WMX_PLAYBACK_MODE_SUBSCRIBED &&
		    state.playlist_pos == 2 && state.volume_left == 30 &&
		    state.track_len == 10000 && state.playing &&
		    g_strcmp0(state.title, "Initial") == 0)
			return TRUE;
		if (kind == WAIT_POSITION_400 && state.time_ms == 400)
			return TRUE;
		if (kind == WAIT_POSITION_199 && state.time_ms == 199)
			return TRUE;
		if (kind == WAIT_LEGACY_INITIAL && state.running &&
		    state.mode == WMX_PLAYBACK_MODE_FALLBACK &&
		    state.playing && state.volume_left == 25 &&
		    state.playlist_pos == 1 && state.track_len == 8000 &&
		    state.time_ms == 500 && g_strcmp0(state.title, "Legacy") == 0)
			return TRUE;
		if (kind == WAIT_POSITION_900 && state.time_ms == 900)
			return TRUE;
		if (kind == WAIT_NOT_RUNNING && !state.running)
			return TRUE;
		g_usleep(5000);
	}
	return FALSE;
}

typedef gboolean (*FakePredicate)(WmxFakeServer *fake);

static gboolean wait_fake(FakePredicate predicate, WmxFakeServer *fake,
			  gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;

	while (g_get_monotonic_time() < deadline)
	{
		if (predicate(fake))
			return TRUE;
		g_usleep(5000);
	}
	return predicate(fake);
}

static gboolean subscribed_complete(WmxFakeServer *fake)
{
	return wmx_fake_server_last_volume(fake) == 60 &&
	       wmx_fake_server_count(fake, CMD_STOP) >= 1;
}

static gboolean legacy_complete(WmxFakeServer *fake)
{
	return wmx_fake_server_last_volume(fake) == 80 &&
	       wmx_fake_server_count(fake, CMD_STOP) >= 1;
}

static gboolean volume_seen(WmxFakeServer *fake)
{
	return wmx_fake_server_count(fake, CMD_SET_VOLUME) >= 1;
}

static gboolean check_button_order(WmxFakeServer *fake,
				   const guint16 *expected,
				   guint expected_count)
{
	guint16 seen[16];
	guint seen_count = 0;
	guint index;

	for (index = 0; index < wmx_fake_server_command_count(fake); index++)
	{
		guint16 command;
		gint value;
		gchar *text = NULL;

		g_assert_true(wmx_fake_server_command_at(fake, index, &command,
							 &value, &text));
		g_free(text);
		if (command == CMD_PLAYLIST_NEXT || command == CMD_PLAY ||
		    command == CMD_PAUSE || command == CMD_STOP ||
		    command == CMD_PLAYLIST_PREV)
		{
			g_assert_cmpuint(seen_count, <, G_N_ELEMENTS(seen));
			seen[seen_count++] = command;
		}
	}
	if (seen_count != expected_count)
		return FALSE;
	return memcmp(seen, expected, expected_count * sizeof (seen[0])) == 0;
}

static void test_subscribed_position_while_volume_delayed(void)
{
	gint session = subscription_session();
	WmxFakeServer *fake = wmx_fake_server_new(session,
						  WMX_FAKE_SUBSCRIBED);
	WmxAsyncClient *client;
	gint i;

	wmx_fake_server_set_playlist(fake, 2, 3, 10000);
	wmx_fake_server_set_volume(fake, 30, 30);
	wmx_fake_server_set_output_time(fake, 200);
	wmx_fake_server_set_title(fake, "Initial");
	wmx_fake_server_set_delay(fake, -1, 400);
	wmx_fake_server_start(fake);
	client = wmx_async_client_new(session, FALSE);
	g_assert_true(wait_state(client, WAIT_SUBSCRIBED_INITIAL));
	wmx_fake_server_push_position(fake, 400);
	g_assert_true(wait_state(client, WAIT_POSITION_400));
	wmx_fake_server_reset_commands(fake);
	wmx_async_client_set_volume(client, 10);
	wmx_async_client_set_volume(client, 20);
	g_assert_true(wait_fake(volume_seen, fake, 1000));
	for (i = 0; i < 100; i++)
		wmx_fake_server_push_position(fake, (guint32) (100 + i));
	g_assert_true(wait_state(client, WAIT_POSITION_199));
	g_assert_cmpuint(wmx_fake_server_count(fake, CMD_STOP), ==, 0);
	g_assert_cmpuint(wmx_fake_server_subscribe_count(fake), ==, 1);
	wmx_async_client_free(client);
	wmx_fake_server_stop(fake);
	wmx_fake_server_free(fake);
}

static void test_subscribed_volume_coalesce_and_order(void)
{
	static const guint16 expected[] = {
		CMD_PLAYLIST_NEXT, CMD_PLAY, CMD_PAUSE, CMD_STOP
	};
	gint session = subscription_session();
	WmxFakeServer *fake = wmx_fake_server_new(session,
						  WMX_FAKE_SUBSCRIBED);
	WmxAsyncClient *client;
	gint i;

	wmx_fake_server_set_playlist(fake, 2, 3, 10000);
	wmx_fake_server_set_volume(fake, 30, 30);
	wmx_fake_server_set_output_time(fake, 200);
	wmx_fake_server_set_title(fake, "Initial");
	wmx_fake_server_set_delay(fake, -1, 300);
	wmx_fake_server_start(fake);
	client = wmx_async_client_new(session, FALSE);
	g_assert_true(wait_state(client, WAIT_SUBSCRIBED_INITIAL));
	wmx_fake_server_reset_commands(fake);
	for (i = 1; i <= 60; i++)
		wmx_async_client_set_volume(client, i);
	wmx_async_client_next(client);
	wmx_async_client_play(client);
	wmx_async_client_pause(client);
	wmx_async_client_stop(client);
	g_assert_true(wait_fake(subscribed_complete, fake, 6000));
	g_assert_cmpuint(wmx_fake_server_count(fake, CMD_SET_VOLUME), <=, 3);
	g_assert_cmpint(wmx_fake_server_last_volume(fake), ==, 60);
	g_assert_true(check_button_order(fake, expected,
					 G_N_ELEMENTS(expected)));
	wmx_async_client_free(client);
	wmx_fake_server_stop(fake);
	wmx_fake_server_free(fake);
}

static void test_legacy_fallback_async(void)
{
	static const guint16 expected[] = {
		CMD_PLAYLIST_NEXT, CMD_PAUSE, CMD_PLAY, CMD_PLAYLIST_PREV,
		CMD_STOP
	};
	gint session = subscription_session();
	WmxFakeServer *fake = wmx_fake_server_new(session, WMX_FAKE_LEGACY);
	WmxAsyncClient *client;
	gint i;

	wmx_fake_server_set_playlist(fake, 1, 2, 8000);
	wmx_fake_server_set_volume(fake, 25, 25);
	wmx_fake_server_set_output_time(fake, 500);
	wmx_fake_server_set_title(fake, "Legacy");
	wmx_fake_server_set_delay(fake, -1, 300);
	wmx_fake_server_start(fake);
	client = wmx_async_client_new(session, TRUE);
	g_assert_true(wait_state(client, WAIT_LEGACY_INITIAL));
	g_assert_cmpuint(wmx_fake_server_subscribe_count(fake), ==, 0);
	wmx_fake_server_reset_commands(fake);
	for (i = 10; i <= 80; i++)
		wmx_async_client_set_volume(client, i);
	wmx_async_client_next(client);
	wmx_async_client_pause(client);
	wmx_async_client_play(client);
	wmx_async_client_prev(client);
	wmx_async_client_stop(client);
	wmx_fake_server_set_output_time(fake, 900);
	g_assert_true(wait_state(client, WAIT_POSITION_900));
	g_assert_true(wait_fake(legacy_complete, fake, 6000));
	g_assert_cmpuint(wmx_fake_server_count(fake, CMD_SET_VOLUME), <=, 3);
	g_assert_cmpint(wmx_fake_server_last_volume(fake), ==, 80);
	g_assert_true(check_button_order(fake, expected,
					 G_N_ELEMENTS(expected)));
	wmx_async_client_free(client);
	wmx_fake_server_stop(fake);
	wmx_fake_server_free(fake);
}

static void test_core_gone_updates_async(void)
{
	gint session = subscription_session();
	WmxFakeServer *fake = wmx_fake_server_new(session,
						  WMX_FAKE_SUBSCRIBED);
	WmxAsyncClient *client;

	wmx_fake_server_set_playlist(fake, 2, 3, 10000);
	wmx_fake_server_set_volume(fake, 30, 30);
	wmx_fake_server_set_title(fake, "Initial");
	wmx_fake_server_start(fake);
	client = wmx_async_client_new(session, FALSE);
	g_assert_true(wait_state(client, WAIT_SUBSCRIBED_INITIAL));
	wmx_fake_server_stop(fake);
	g_assert_true(wait_state(client, WAIT_NOT_RUNNING));
	wmx_async_client_free(client);
	wmx_fake_server_free(fake);
}

static void test_playlist_and_window_commands(void)
{
	gint session = subscription_session();
	WmxFakeServer *fake = wmx_fake_server_new(session, WMX_FAKE_LEGACY);
	WmxAsyncClient *client;
	gint64 deadline;
	guint16 command;
	gint value;
	gchar *text = NULL;
	guint index = 0;
	gboolean saw_add = FALSE;

	wmx_fake_server_start(fake);
	client = wmx_async_client_new(session, FALSE);
	wmx_async_client_toggle_main_window(client);
	wmx_async_client_toggle_playlist_window(client);
	wmx_async_client_seek(client, 3, 10);
	wmx_async_client_playlist_clear(client);
	wmx_async_client_playlist_add_url(client, "file:///tmp/a.mp3");
	wmx_async_client_play(client);
	deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	while (g_get_monotonic_time() < deadline &&
	       wmx_fake_server_count(fake, CMD_PLAY) < 1)
		g_usleep(5000);
	g_assert_cmpuint(wmx_fake_server_count(fake, CMD_MAIN_WIN_TOGGLE),
			 ==, 1);
	g_assert_cmpuint(wmx_fake_server_count(fake, CMD_PL_WIN_TOGGLE), ==, 1);
	g_assert_cmpuint(wmx_fake_server_count(fake, CMD_JUMP_TO_TIME), ==, 1);
	g_assert_cmpuint(wmx_fake_server_count(fake, CMD_PLAYLIST_CLEAR), ==, 1);
	g_assert_cmpuint(wmx_fake_server_count(fake, CMD_PLAY), ==, 1);
	while (wmx_fake_server_command_at(fake, index, &command, &value, &text))
	{
		if (command == CMD_PLAYLIST_ADD_URL_STRING)
		{
			g_assert_cmpstr(text, ==, "file:///tmp/a.mp3");
			saw_add = TRUE;
		}
		if (command == CMD_JUMP_TO_TIME)
			g_assert_cmpint(value, ==, 3000);
		g_free(text);
		text = NULL;
		index++;
	}
	g_assert_true(saw_add);
	wmx_async_client_free(client);
	wmx_fake_server_stop(fake);
	wmx_fake_server_free(fake);
}

int main(int argc, char **argv)
{
	signal(SIGPIPE, SIG_IGN);
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("SNAP_INSTANCE_NAME");
	g_test_init(&argc, &argv, NULL);
	g_log_set_always_fatal(G_LOG_LEVEL_ERROR | G_LOG_LEVEL_CRITICAL);
	g_test_add_func("/wmxmms/async-position-while-volume-delayed",
			test_subscribed_position_while_volume_delayed);
	g_test_add_func("/wmxmms/async-subscribed-volume-coalesce-order",
			test_subscribed_volume_coalesce_and_order);
	g_test_add_func("/wmxmms/async-v1-fallback",
			test_legacy_fallback_async);
	g_test_add_func("/wmxmms/async-core-gone",
			test_core_gone_updates_async);
	g_test_add_func("/wmxmms/async-playlist-and-window-commands",
			test_playlist_and_window_commands);
	return g_test_run();
}
