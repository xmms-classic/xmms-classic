#include "ffaudio-playlist-test.h"
#include "playlist_internal.h"
#include "playlist_notify.h"
#include "playlist_transition.h"
#include "General/song_change/song_change_core.h"

#include <string.h>

#define MAX_RECORDED_ACTIONS 32

typedef struct
{
	gchar *commands[MAX_RECORDED_ACTIONS];
	gint count;
}
ActionLog;

static void action_log_clear(ActionLog *log)
{
	gint i;

	for (i = 0; i < log->count; i++)
		g_free(log->commands[i]);
	memset(log, 0, sizeof *log);
}

static void record_action(const gchar *command, gpointer user_data)
{
	ActionLog *log = user_data;

	if (log->count < MAX_RECORDED_ACTIONS)
		log->commands[log->count++] = g_strdup(command);
}

static void drain_main(void)
{
	while (g_main_context_iteration(NULL, FALSE))
		;
}

static void flush_main(void)
{
	drain_main();
	drain_main();
}

static gboolean pump_actions(ActionLog *log, gint want, gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (log->count < want && g_get_monotonic_time() < deadline)
	{
		drain_main();
		g_usleep(1000);
	}
	drain_main();
	return log->count >= want;
}

static gint64 fake_position_now_us;

static gint64 fake_position_clock(void)
{
	return fake_position_now_us;
}

static PlaylistEntry *add_entry_info(const gchar *filename,
				     const gchar *title, gint length)
{
	PlaylistEntry *entry = g_new0(PlaylistEntry, 1);

	entry->filename = g_strdup(filename);
	entry->title = g_strdup(title);
	entry->length = length;
	PL_LOCK();
	playlist = g_list_append(playlist, entry);
	PL_UNLOCK();
	return entry;
}

static void set_current_entry(PlaylistEntry *entry)
{
	PL_LOCK();
	playlist_set_current_locked(entry);
	PL_UNLOCK();
}

static void teardown_song_change(SongChangeActions *actions,
				 ActionLog *log)
{
	song_change_actions_stop(actions);
	song_change_actions_free(actions);
	drain_main();
	action_log_clear(log);
}

static void test_song_change_formats(void)
{
	InputPlugin *plugin;
	SongChangeActions *actions;
	ActionLog log = {0};
	PlaylistEntry *entry;

	setup_host(&plugin);
	actions = song_change_actions_new();
	song_change_actions_set_commands(
		actions,
		"start:%s|%n|%f|%t|%l|%r|%F|%c|%p",
		"after:%s|%t|%l|%p",
		"end:%s|%f|%t|%l|%r|%F|%c|%p");
	song_change_actions_set_recorder(actions, record_action, &log);
	song_change_actions_start(actions);
	entry = add_entry_info("/tmp/a $b.mp3", "A \"B\" $HOME", 5000);
	set_current_entry(entry);
	fake_position_now_us = 2000000;
	playlist_notify_set_position_clock(fake_position_clock);
	playlist_notify_playback_start();
	playlist_notify_playback_started("/tmp/a $b.mp3");
	playlist_set_info("A \"B\" $HOME", 5000, 128000, 44100, 2);
	g_assert_true(pump_actions(&log, 1, 1000));
	g_assert_cmpstr(log.commands[0], ==,
			"start:A \\\"B\\\" \\$HOME|A \\\"B\\\" \\$HOME|"
			"/tmp/a \\$b.mp3|01|5000|128000|44100|2|1");

	playlist_set_info("Updated", 5000, 128000, 44100, 2);
	flush_main();
	g_assert_cmpint(log.count, ==, 1);

	playlist_notify_playback_position(4950);
	g_assert_true(pump_actions(&log, 2, 1000));
	g_assert_cmpstr(log.commands[1], ==,
			"after:Updated|01|5000|1");
	fake_position_now_us +=
		PLAYLIST_NOTIFY_POSITION_INTERVAL_MS * G_TIME_SPAN_MILLISECOND;
	playlist_notify_playback_position(4990);
	flush_main();
	g_assert_cmpint(log.count, ==, 2);

	playlist_notify_playback_stopped();
	flush_main();
	g_assert_cmpint(log.count, ==, 2);

	playlist_notify_playback_ended();
	g_assert_true(pump_actions(&log, 3, 1000));
	g_assert_cmpstr(log.commands[2], ==,
			"end:Updated|/tmp/a \\$b.mp3|01|5000|0|0|0|0");
	playlist_notify_playback_ended();
	flush_main();
	g_assert_cmpint(log.count, ==, 3);
	playlist_notify_set_position_clock(NULL);
	teardown_song_change(actions, &log);
	teardown_host(plugin);
	drain_main();
}

static void test_song_change_rapid_fixtures(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-song-change-rapid");
	GByteArray *first_pcm, *second_pcm;
	InputPlugin *plugin;
	SongChangeActions *actions;
	ActionLog log = {0};
	gchar *expected;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *first = encode_track(ctx, "first.wav", 4800, 440,
					       "First", &first_pcm);
	g_autofree gchar *second = encode_track(ctx, "second.wav", 4800, 660,
						"Second", &second_pcm);
	setup_host(&plugin);
	actions = song_change_actions_new();
	song_change_actions_set_commands(actions, "start:%f|%t|%p", "", "");
	song_change_actions_set_recorder(actions, record_action, &log);
	song_change_actions_start(actions);
	add_entry(first);
	add_entry(second);
	playlist_play();
	playlist_next();
	g_assert_true(pump_actions(&log, 2, 5000));
	flush_main();
	g_assert_cmpint(log.count, ==, 2);
	expected = g_strdup_printf("start:%s|01|1", first);
	g_assert_cmpstr(log.commands[0], ==, expected);
	g_free(expected);
	expected = g_strdup_printf("start:%s|02|1", second);
	g_assert_cmpstr(log.commands[1], ==, expected);
	g_free(expected);
	teardown_song_change(actions, &log);
	teardown_host(plugin);
	drain_main();
	g_byte_array_unref(first_pcm);
	g_byte_array_unref(second_pcm);
}

static void test_song_change_no_advance_end_fixture(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-song-change-npa");
	GByteArray *pcm;
	InputPlugin *plugin;
	SongChangeActions *actions;
	ActionLog log = {0};
	gchar *expected;
	gchar *expected_end;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *track = encode_track(ctx, "npa.wav", 4800, 440,
					       "NoAdvance", &pcm);
	setup_host(&plugin);
	actions = song_change_actions_new();
	song_change_actions_set_commands(actions, "start:%f|%t|%p", "",
					 "end:%f|%t|%p");
	song_change_actions_set_recorder(actions, record_action, &log);
	song_change_actions_start(actions);
	add_entry(track);
	cfg.no_playlist_advance = TRUE;
	playlist_play();
	g_assert_true(pump_actions(&log, 1, 5000));
	playlist_eof_reached();
	g_assert_true(pump_actions(&log, 2, 5000));
	expected = g_strdup_printf("start:%s|01|1", track);
	expected_end = g_strdup_printf("end:%s|01|0", track);
	g_assert_cmpstr(log.commands[0], ==, expected);
	g_assert_cmpstr(log.commands[1], ==, expected_end);
	flush_main();
	g_assert_cmpint(log.count, ==, 2);
	g_free(expected_end);
	g_free(expected);
	cfg.no_playlist_advance = FALSE;
	teardown_song_change(actions, &log);
	teardown_host(plugin);
	drain_main();
	g_byte_array_unref(pcm);
}

static void test_song_change_repeated_stop_fixture(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-song-change-repeat");
	GByteArray *pcm;
	InputPlugin *plugin;
	SongChangeActions *actions;
	ActionLog log = {0};
	gchar *expected;
	gchar *expected_end;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *track = encode_track(ctx, "repeat.wav", 4800, 440,
					       "Repeat", &pcm);
	setup_host(&plugin);
	actions = song_change_actions_new();
	song_change_actions_set_commands(actions, "start:%f|%t|%p", "",
					 "end:%f|%t|%p");
	song_change_actions_set_recorder(actions, record_action, &log);
	song_change_actions_start(actions);
	add_entry(track);
	playlist_play();
	g_assert_true(pump_actions(&log, 1, 5000));
	expected = g_strdup_printf("start:%s|01|1", track);
	g_assert_cmpstr(log.commands[0], ==, expected);
	input_stop();
	flush_main();
	g_assert_cmpint(log.count, ==, 1);
	playlist_play();
	g_assert_true(pump_actions(&log, 2, 5000));
	g_assert_cmpstr(log.commands[1], ==, expected);
	playlist_eof_reached();
	g_assert_true(pump_actions(&log, 3, 5000));
	expected_end = g_strdup_printf("end:%s|01|0", track);
	g_assert_cmpstr(log.commands[2], ==, expected_end);
	flush_main();
	g_assert_cmpint(log.count, ==, 3);
	g_free(expected_end);
	g_free(expected);
	teardown_song_change(actions, &log);
	teardown_host(plugin);
	drain_main();
	g_byte_array_unref(pcm);
}

void playlist_ffaudio_song_change_register_tests(void)
{
	g_test_add_func("/ffaudio-playlist/song-change-formats",
			test_song_change_formats);
	g_test_add_func("/ffaudio-playlist/song-change-rapid-fixtures",
			test_song_change_rapid_fixtures);
	g_test_add_func("/ffaudio-playlist/song-change-repeated-stop-fixture",
			test_song_change_repeated_stop_fixture);
	g_test_add_func("/ffaudio-playlist/song-change-no-advance-end",
			test_song_change_no_advance_end_fixture);
}
