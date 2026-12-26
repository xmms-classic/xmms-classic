#include "ffaudio-playlist-test.h"
#include "playlist_internal.h"
#include "playlist_notify.h"

static void pump_main_events(void)
{
	while (g_main_context_iteration(NULL, FALSE))
		;
}

static gboolean pump_until_title(const char *title, gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (g_get_monotonic_time() < deadline)
	{
		pump_main_events();
		if (g_strcmp0(current_title(), title) == 0)
			return TRUE;
		g_usleep(1000);
	}
	return FALSE;
}

static gboolean pump_until_status(const char *status, gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (g_get_monotonic_time() < deadline)
	{
		pump_main_events();
		if (g_strcmp0(input_get_info_text(), status) == 0)
			return TRUE;
		g_usleep(1000);
	}
	return FALSE;
}

static void pump_status_unchanged(const char *status, gint settle_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		settle_ms * G_TIME_SPAN_MILLISECOND;

	while (g_get_monotonic_time() < deadline)
	{
		pump_main_events();
		g_usleep(1000);
	}
	g_assert_cmpstr(input_get_info_text(), ==, status);
}

/*
 * One worker thread serves several tracks: each playback captures a fresh
 * identity and the same thread keeps delivering with it.
 */
static void test_identity_persistent_worker_reuse(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-identity-reuse");
	GByteArray *first_pcm, *second_pcm;
	InputPlugin *plugin;
	CallbackWorker worker;
	pthread_t thread;
	PlaybackIdentity first, second;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *first_track = encode_track(ctx, "first.wav", 4800,
						     440, "First", &first_pcm);
	g_autofree gchar *second_track = encode_track(ctx, "second.wav", 4800,
						      660, "Second",
						      &second_pcm);
	setup_host(&plugin);
	add_entry(first_track);
	add_entry(second_track);
	playlist_play();
	g_assert_true(pump_until_title("Host - First", 5000));
	first = playlist_notify_playback_identity();
	callback_worker_init(&worker, &thread, plugin);
	callback_worker_call_id(&worker, FALSE, first, "Worker One");
	g_assert_true(pump_until_title("Worker One", 5000));

	playlist_next();
	g_assert_true(pump_until_title("Host - Second", 5000));
	second = playlist_notify_playback_identity();
	g_assert_cmpuint(second.playback_id, !=, first.playback_id);
	callback_worker_call_id(&worker, FALSE, second, "Worker Two");
	g_assert_true(pump_until_title("Worker Two", 5000));

	callback_worker_free(&worker, thread);
	g_byte_array_unref(first_pcm);
	g_byte_array_unref(second_pcm);
	teardown_host(plugin);
}

/* An HTTP-style helper thread reports status with the captured identity; the
 * retired track's identity is rejected and the new one is accepted. */
static void test_identity_http_helper_status(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-identity-helper");
	GByteArray *pcm;
	InputPlugin *plugin;
	CallbackWorker helper;
	pthread_t thread;
	PlaybackIdentity first, second;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *track = encode_track(ctx, "helper.wav", 4800, 440,
					       "Helper", &pcm);
	setup_host(&plugin);
	add_entry(track);
	add_entry(track);
	playlist_play();
	g_assert_true(pump_until_title("Host - Helper", 5000));
	first = playlist_notify_playback_identity();
	callback_worker_init(&helper, &thread, plugin);
	callback_worker_call_id(&helper, TRUE, first, "CONNECTING TO host");
	g_assert_true(pump_until_status("CONNECTING TO host", 5000));

	playlist_next();
	g_assert_true(pump_until_title("Host - Helper", 5000));
	pump_status_unchanged(NULL, 100);
	second = playlist_notify_playback_identity();
	g_assert_cmpuint(second.playback_id, !=, first.playback_id);

	callback_worker_call_id(&helper, TRUE, first, "STALE STATUS");
	pump_status_unchanged(NULL, 100);

	callback_worker_call_id(&helper, TRUE, second, "PRE-BUFFERING");
	g_assert_true(pump_until_status("PRE-BUFFERING", 5000));

	callback_worker_free(&helper, thread);
	g_byte_array_unref(pcm);
	teardown_host(plugin);
}

/* Callbacks without an identity keep working through the legacy path. */
static void test_legacy_callback_fallback(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-legacy-fallback");
	GByteArray *pcm;
	InputPlugin *plugin;
	CallbackWorker worker;
	pthread_t thread;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *track = encode_track(ctx, "legacy.wav", 4800, 440,
					       "Legacy", &pcm);
	setup_host(&plugin);
	add_entry(track);
	playlist_play();
	g_assert_true(pump_until_title("Host - Legacy", 5000));
	callback_worker_init(&worker, &thread, plugin);

	callback_worker_call(&worker, FALSE, "Worker legacy metadata");
	g_assert_true(pump_until_title("Worker legacy metadata", 5000));
	callback_worker_call(&worker, TRUE, "Worker legacy status");
	g_assert_true(pump_until_status("Worker legacy status", 5000));

	input_seek(0);
	callback_worker_call(&worker, FALSE, "Legacy after seek");
	g_assert_true(pump_until_title("Legacy after seek", 5000));

	callback_worker_free(&worker, thread);
	g_byte_array_unref(pcm);
	teardown_host(plugin);
}

void playlist_ffaudio_identity_register_tests(void)
{
	g_test_add_func("/ffaudio-playlist/identity-persistent-worker-reuse",
			test_identity_persistent_worker_reuse);
	g_test_add_func("/ffaudio-playlist/identity-http-helper-status",
			test_identity_http_helper_status);
	g_test_add_func("/ffaudio-playlist/legacy-callback-fallback",
			test_legacy_callback_fallback);
}
