#include "playlist-notify-test.h"

/* One worker thread serves several tracks with each track's own identity. */
static void test_identity_persistent_worker_reuse(void)
{
	MetaCapture capture = {0};
	InfoWorker worker;
	pthread_t thread;
	guint listener;
	PlaybackIdentity first, second;

	reset_state();
	add_entry("/tmp/a.mp3", "A", 1000);
	add_entry("/tmp/b.mp3", "B", 1000);
	set_current_at(0);
	playlist_notify_playback_start();
	first = playlist_notify_playback_identity();
	listener = playlist_notify_add_metadata_listener(on_metadata, &capture);
	info_worker_init(&worker, &thread);

	info_worker_call_id(&worker, first, "First track");
	g_assert_true(pump_until_count(&capture.count, 1, 500));
	g_assert_true(current_title_is("First track"));

	set_current_at(1);
	playlist_notify_playback_start();
	second = playlist_notify_playback_identity();
	g_assert_cmpuint(second.playback_id, !=, first.playback_id);
	info_worker_call_id(&worker, second, "Second track");
	g_assert_true(pump_until_count(&capture.count, 2, 500));
	g_assert_cmpstr(capture.events[1].title, ==, "Second track");
	g_assert_cmpuint(capture.events[1].playback_id, ==,
			 second.playback_id);
	g_assert_true(current_title_is("Second track"));

	info_worker_free(&worker, thread);
	playlist_notify_remove_metadata_listener(listener);
	meta_capture_free(&capture);
}

/* The first callback after a seek carries the active identity. */
static void test_identity_first_callback_after_seek(void)
{
	MetaCapture capture = {0};
	InfoWorker worker;
	pthread_t thread;
	guint listener;
	guint64 id;
	PlaybackIdentity identity;

	reset_state();
	add_entry("/tmp/a.mp3", "A", 5000);
	set_current_at(0);
	playlist_notify_playback_start();
	id = playlist_notify_playback_id();
	identity = playlist_notify_playback_identity();
	listener = playlist_notify_add_metadata_listener(on_metadata, &capture);
	info_worker_init(&worker, &thread);

	info_worker_call_id(&worker, identity, "Before seek");
	g_assert_true(pump_until_count(&capture.count, 1, 500));

	playlist_notify_playback_seek();
	g_assert_cmpuint(playlist_notify_playback_id(), ==, id);
	g_assert_true(playlist_notify_identity_current(identity));

	info_worker_call_id(&worker, identity, "First after seek");
	g_assert_true(pump_until_count(&capture.count, 2, 500));
	g_assert_cmpstr(capture.events[1].title, ==, "First after seek");
	g_assert_cmpuint(capture.events[1].playback_id, ==, id);
	g_assert_true(current_title_is("First after seek"));

	info_worker_free(&worker, thread);
	playlist_notify_remove_metadata_listener(listener);
	meta_capture_free(&capture);
}

/* An HTTP helper thread reports status with the captured identity. */
static void test_identity_http_helper_status(void)
{
	InfoWorker helper;
	pthread_t thread;
	PlaybackIdentity first, second;
	gchar *initial;

	reset_state();
	add_entry("/tmp/a.mp3", "A", 1000);
	add_entry("/tmp/b.mp3", "B", 1000);
	set_current_at(0);
	playlist_notify_playback_start();
	first = playlist_notify_playback_identity();
	info_worker_init(&helper, &thread);
	initial = g_strdup(applied_info_text);

	info_worker_call_text_id(&helper, first, "CONNECTING TO host");
	pump_for_ms(30);
	g_assert_cmpstr(applied_info_text, ==, "CONNECTING TO host");

	set_current_at(1);
	playlist_notify_playback_start();
	second = playlist_notify_playback_identity();
	g_assert_cmpuint(second.playback_id, !=, first.playback_id);

	info_worker_call_text_id(&helper, first, "STALE STATUS");
	pump_for_ms(30);
	g_assert_cmpstr(applied_info_text, ==, "CONNECTING TO host");

	info_worker_call_text_id(&helper, second, "PRE-BUFFERING");
	pump_for_ms(30);
	g_assert_cmpstr(applied_info_text, ==, "PRE-BUFFERING");

	info_worker_free(&helper, thread);
	g_free(initial);
}

/* Callbacks without an identity keep working through the legacy path. */
static void test_legacy_callback_fallback(void)
{
	MetaCapture capture = {0};
	InfoWorker worker;
	pthread_t thread;
	guint listener;

	reset_state();
	add_entry("/tmp/a.mp3", "A", 5000);
	set_current_at(0);
	playlist_notify_playback_start();
	listener = playlist_notify_add_metadata_listener(on_metadata, &capture);
	info_worker_init(&worker, &thread);

	info_worker_call(&worker, "Legacy metadata");
	g_assert_true(pump_until_count(&capture.count, 1, 500));
	g_assert_true(current_title_is("Legacy metadata"));

	playlist_notify_playback_seek();
	info_worker_call(&worker, "Legacy after seek");
	g_assert_true(pump_until_count(&capture.count, 2, 500));
	g_assert_true(current_title_is("Legacy after seek"));

	info_worker_call_full(&worker, FALSE, (PlaybackIdentity){0, 0}, TRUE,
			      "Legacy status");
	pump_for_ms(30);
	g_assert_cmpstr(applied_info_text, ==, "Legacy status");

	info_worker_free(&worker, thread);
	playlist_notify_remove_metadata_listener(listener);
	meta_capture_free(&capture);
}

void playlist_model_identity_register_tests(void)
{
	g_test_add_func("/playlist-model/identity-persistent-worker-reuse",
			test_identity_persistent_worker_reuse);
	g_test_add_func("/playlist-model/identity-first-callback-after-seek",
			test_identity_first_callback_after_seek);
	g_test_add_func("/playlist-model/identity-http-helper-status",
			test_identity_http_helper_status);
	g_test_add_func("/playlist-model/legacy-callback-fallback",
			test_legacy_callback_fallback);
}
