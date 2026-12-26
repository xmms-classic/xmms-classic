#include <glib.h>
#include "ffaudio-playlist-test.h"
#include "playlist_internal.h"
#include "playlist_notify.h"

typedef struct
{
	guint64 ids[16];
	gchar *titles[16];
	gint count;
	gboolean on_main;
}
MetaLog;

typedef struct
{
	guint64 ids[16];
	gint times[16];
	gint count;
	gboolean on_main;
}
PosLog;

static void meta_log_clear(MetaLog *log)
{
	gint i;

	for (i = 0; i < log->count; i++)
		g_free(log->titles[i]);
	memset(log, 0, sizeof *log);
}

static void on_host_metadata(const PlaylistNotifyMetadata *metadata,
			     gpointer user_data)
{
	MetaLog *log = user_data;

	if (!metadata || log->count >= 16)
		return;
	log->ids[log->count] = metadata->playback_id;
	log->titles[log->count] = g_strdup(metadata->title);
	log->on_main = g_thread_self() == host_thread;
	log->count++;
}

static void on_host_position(const PlaylistNotifyPosition *position,
			     gpointer user_data)
{
	PosLog *log = user_data;

	if (log->count >= 16)
		return;
	log->ids[log->count] = position->playback_id;
	log->times[log->count] = position->time_ms;
	log->on_main = g_thread_self() == host_thread;
	log->count++;
}

static gboolean pump_metadata(MetaLog *log, gint want)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (log->count < want && g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(1000);
	}
	while (g_main_context_iteration(NULL, FALSE))
		;
	return log->count >= want;
}

static gboolean pump_position(PosLog *log, gint want, gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() + timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (log->count < want && g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(1000);
	}
	while (g_main_context_iteration(NULL, FALSE))
		;
	return log->count >= want;
}

static void test_repeated_track_identity(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-repeat-id");
	GByteArray *pcm;
	InputPlugin *plugin;
	MetaLog meta = {0};
	guint listener;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *track = encode_track(ctx, "repeat.wav", 4800, 440,
					       "Repeat", &pcm);
	setup_host(&plugin);
	listener = playlist_notify_add_metadata_listener(on_host_metadata,
							 &meta);
	add_entry(track);
	add_entry(track);
	playlist_play();
	g_assert_true(pump_until(1, 2, FALSE));
	g_assert_true(pump_metadata(&meta, 2));
	g_assert_true(pump_until(-1, -1, TRUE));
	g_assert_true(pump_metadata(&meta, 2));
	g_assert_cmpint(meta.count, ==, 2);
	g_assert_true(meta.on_main);
	g_assert_cmpuint(meta.ids[0], !=, 0);
	g_assert_cmpuint(meta.ids[1], !=, meta.ids[0]);
	g_assert_cmpstr(meta.titles[0], ==, "Host - Repeat");
	g_assert_cmpstr(meta.titles[1], ==, "Host - Repeat");
	g_assert_cmpint(clears, ==, 1);
	playlist_notify_remove_metadata_listener(listener);
	meta_log_clear(&meta);
	g_byte_array_unref(pcm);
	teardown_host(plugin);
}

static void test_seek_invalidates_stale_updates(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-seek-stale");
	GByteArray *pcm;
	InputPlugin *plugin;
	MetaLog meta = {0};
	PosLog pos = {0};
	guint meta_listener, pos_listener;
	guint64 id;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *track = encode_track(ctx, "seek.wav", 4800, 440,
					       "Seek", &pcm);
	setup_host(&plugin);
	meta_listener = playlist_notify_add_metadata_listener(on_host_metadata,
							      &meta);
	pos_listener = playlist_notify_add_position_listener(on_host_position,
							     &pos);
	add_entry(track);
	playlist_play();
	id = playlist_notify_playback_id();
	g_assert_cmpuint(id, !=, 0);
	playlist_set_info("Stale", 1000, 128000, 44100, 2);
	playlist_notify_playback_position(111);
	input_seek(0);
	g_assert_cmpuint(playlist_notify_playback_id(), ==, id);
	{
		gint64 deadline = g_get_monotonic_time() +
			150 * G_TIME_SPAN_MILLISECOND;

		while (g_get_monotonic_time() < deadline)
		{
			while (g_main_context_iteration(NULL, FALSE))
				;
			g_usleep(1000);
		}
	}
	g_assert_cmpint(meta.count, ==, 0);
	g_assert_cmpint(pos.count, ==, 0);

	playlist_set_info("Fresh", 2000, 96000, 48000, 2);
	playlist_notify_playback_position(2222);
	g_assert_true(pump_metadata(&meta, 1));
	g_assert_true(pump_position(&pos, 1, 500));
	g_assert_cmpuint(meta.ids[0], ==, id);
	g_assert_cmpstr(meta.titles[0], ==, "Fresh");
	g_assert_true(meta.on_main);
	g_assert_cmpuint(pos.ids[0], ==, id);
	g_assert_cmpint(pos.times[0], ==, 2222);
	g_assert_true(pos.on_main);
	playlist_notify_remove_metadata_listener(meta_listener);
	playlist_notify_remove_position_listener(pos_listener);
	meta_log_clear(&meta);
	g_byte_array_unref(pcm);
	teardown_host(plugin);
}

static void test_late_decoder_callback_rejected(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-late-callback");
	GByteArray *first_pcm, *second_pcm;
	InputPlugin *plugin;
	MetaLog meta = {0};
	PlaylistNotifyToken old_token;
	guint listener;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *first = encode_track(ctx, "first.wav", 4800, 440,
					       "First", &first_pcm);
	g_autofree gchar *second = encode_track(ctx, "second.wav", 4800, 660,
					        "Second", &second_pcm);
	setup_host(&plugin);
	listener = playlist_notify_add_metadata_listener(on_host_metadata,
							 &meta);
	add_entry(first);
	add_entry(second);
	playlist_play();
	old_token = playlist_notify_token();
	playlist_next();
	g_assert_false(playlist_notify_token_current(old_token));
	playlist_notify_song_info_for(old_token, 128000, 44100, 2);
	g_assert_true(pump_metadata(&meta, 1));
	g_assert_true(pump_until(-1, -1, TRUE));
	while (g_main_context_iteration(NULL, FALSE))
		;
	g_assert_cmpint(meta.count, ==, 1);
	g_assert_cmpstr(meta.titles[0], ==, "Host - Second");
	playlist_notify_remove_metadata_listener(listener);
	meta_log_clear(&meta);
	g_byte_array_unref(first_pcm);
	g_byte_array_unref(second_pcm);
	teardown_host(plugin);
}

static void test_rapid_track_transition_drops_stale_metadata(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-rapid-transition");
	GByteArray *first_pcm, *second_pcm;
	InputPlugin *plugin;
	MetaLog meta = {0};
	guint listener;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *first = encode_track(ctx, "first.wav", 4800, 440,
					       "First", &first_pcm);
	g_autofree gchar *second = encode_track(ctx, "second.wav", 4800, 660,
					        "Second", &second_pcm);
	setup_host(&plugin);
	listener = playlist_notify_add_metadata_listener(on_host_metadata,
							 &meta);
	add_entry(first);
	add_entry(second);
	playlist_play();
	/* Track one metadata is still queued; switching before the main
	 * loop drains it must reject the stale update. */
	playlist_next();
	g_assert_true(pump_metadata(&meta, 1));
	g_assert_true(pump_until(-1, -1, TRUE));
	while (g_main_context_iteration(NULL, FALSE))
		;
	g_assert_cmpint(meta.count, ==, 1);
	g_assert_cmpstr(meta.titles[0], ==, "Host - Second");
	playlist_notify_remove_metadata_listener(listener);
	meta_log_clear(&meta);
	g_byte_array_unref(first_pcm);
	g_byte_array_unref(second_pcm);
	teardown_host(plugin);
}


void playlist_ffaudio_notify_register_tests(void)
{
	g_test_add_func("/ffaudio-playlist/repeated-track-identity",
			test_repeated_track_identity);
	g_test_add_func("/ffaudio-playlist/seek-invalidates-stale-updates",
			test_seek_invalidates_stale_updates);
	g_test_add_func("/ffaudio-playlist/late-decoder-callback-rejected",
			test_late_decoder_callback_rejected);
	g_test_add_func("/ffaudio-playlist/rapid-transition-drops-stale-metadata",
			test_rapid_track_transition_drops_stale_metadata);
}
