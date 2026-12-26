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
	plugin->set_info((char *)"Stale", 1000, 128000, 44100, 2);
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

	plugin->set_info((char *)"Fresh", 2000, 96000, 48000, 2);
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

static gpointer callback_worker(gpointer data)
{
	CallbackWorker *worker = data;

	for (;;)
	{
		gboolean text, has_identity;
		PlaybackIdentity identity;
		const char *value;
		gint length, rate, freq, nch;

		g_mutex_lock(&worker->mutex);
		while (!worker->pending)
			g_cond_wait(&worker->cond, &worker->mutex);
		text = worker->text;
		has_identity = worker->has_identity;
		identity = worker->identity;
		value = worker->value;
		length = worker->length;
		rate = worker->rate;
		freq = worker->freq;
		nch = worker->nch;
		worker->pending = FALSE;
		g_mutex_unlock(&worker->mutex);
		if (!value)
			break;
		if (text && has_identity)
			playlist_notify_info_text_set_identity(identity, value);
		else if (text)
			worker->plugin->set_info_text((char *) value);
		else if (has_identity)
			playlist_set_info_identity(identity, (char *) value,
						   length, rate, freq, nch);
		else
			worker->plugin->set_info((char *) value, length, rate,
						 freq, nch);
		g_mutex_lock(&worker->mutex);
		worker->finished = TRUE;
		g_cond_signal(&worker->cond);
		g_mutex_unlock(&worker->mutex);
	}
	return NULL;
}

void callback_worker_init(CallbackWorker *worker, pthread_t *thread,
				 InputPlugin *plugin)
{
	memset(worker, 0, sizeof *worker);
	worker->plugin = plugin;
	g_mutex_init(&worker->mutex);
	g_cond_init(&worker->cond);
	gint rc = pthread_create(thread, NULL, callback_worker, worker);

	g_assert_cmpint(rc, ==, 0);
}

void callback_worker_call_full(CallbackWorker *worker, gboolean text,
				      gboolean has_identity,
				      PlaybackIdentity identity,
				      const char *value)
{
	g_mutex_lock(&worker->mutex);
	worker->text = text;
	worker->has_identity = has_identity;
	worker->identity = identity;
	worker->value = value;
	worker->length = 1000;
	worker->rate = 128000;
	worker->freq = 44100;
	worker->nch = 2;
	worker->finished = FALSE;
	worker->pending = TRUE;
	g_cond_signal(&worker->cond);
	while (!worker->finished)
		g_cond_wait(&worker->cond, &worker->mutex);
	g_mutex_unlock(&worker->mutex);
}

void callback_worker_call(CallbackWorker *worker, gboolean text,
				 const char *value)
{
	callback_worker_call_full(worker, text, FALSE, (PlaybackIdentity){0, 0},
				  value);
}

void callback_worker_call_id(CallbackWorker *worker, gboolean text,
				    PlaybackIdentity identity,
				    const char *value)
{
	callback_worker_call_full(worker, text, TRUE, identity, value);
}

void callback_worker_free(CallbackWorker *worker, pthread_t thread)
{
	g_mutex_lock(&worker->mutex);
	worker->value = NULL;
	worker->pending = TRUE;
	g_cond_signal(&worker->cond);
	g_mutex_unlock(&worker->mutex);
	pthread_join(thread, NULL);
	g_mutex_clear(&worker->mutex);
	g_cond_clear(&worker->cond);
}

static void pump_main_events(void)
{
	while (g_main_context_iteration(NULL, FALSE))
		;
}

static void test_late_decoder_callback_rejected(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-late-callback");
	GByteArray *first_pcm, *second_pcm;
	InputPlugin *plugin;
	MetaLog meta = {0};
	CallbackWorker worker;
	pthread_t worker_thread;
	guint listener;
	guint64 second_id;
	PlaybackIdentity first_identity, second_identity;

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
	g_assert_true(pump_metadata(&meta, 1));
	g_assert_cmpstr(current_title(), ==, "Host - First");
	first_identity = playlist_notify_playback_identity();
	callback_worker_init(&worker, &worker_thread, plugin);
	callback_worker_call_id(&worker, FALSE, first_identity,
				"Worker First");
	g_assert_true(pump_metadata(&meta, 2));
	g_assert_cmpstr(meta.titles[1], ==, "Worker First");
	g_assert_cmpstr(current_title(), ==, "Worker First");

	playlist_next();
	g_assert_true(pump_metadata(&meta, 3));
	g_assert_cmpstr(current_title(), ==, "Host - Second");
	second_id = meta.ids[2];
	g_assert_cmpuint(second_id, !=, meta.ids[0]);
	second_identity = playlist_notify_playback_identity();

	callback_worker_call_id(&worker, FALSE, first_identity,
				"Late metadata");
	callback_worker_call_id(&worker, TRUE, first_identity,
				"Late old status");
	pump_main_events();
	g_assert_cmpint(meta.count, ==, 3);
	g_assert_cmpstr(current_title(), ==, "Host - Second");
	g_assert_null(input_get_info_text());

	callback_worker_call_id(&worker, FALSE, second_identity,
				"Fresh metadata");
	g_assert_true(pump_metadata(&meta, 4));
	g_assert_cmpstr(meta.titles[3], ==, "Fresh metadata");
	g_assert_cmpuint(meta.ids[3], ==, second_id);
	g_assert_cmpstr(current_title(), ==, "Fresh metadata");
	callback_worker_call_id(&worker, TRUE, second_identity,
				"Track two status");
	pump_main_events();
	g_assert_cmpstr(input_get_info_text(), ==, "Track two status");

	input_seek(0);
	g_assert_cmpuint(playlist_notify_playback_id(), ==, second_id);
	callback_worker_call_id(&worker, FALSE, second_identity,
				"First after seek");
	g_assert_true(pump_metadata(&meta, 5));
	g_assert_cmpstr(meta.titles[4], ==, "First after seek");
	g_assert_cmpstr(current_title(), ==, "First after seek");
	callback_worker_call_id(&worker, TRUE, second_identity,
				"Fresh status after seek");
	pump_main_events();
	g_assert_cmpstr(input_get_info_text(), ==, "Fresh status after seek");

	callback_worker_free(&worker, worker_thread);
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
