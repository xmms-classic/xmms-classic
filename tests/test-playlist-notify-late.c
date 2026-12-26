#include "playlist-notify-test.h"

static gpointer info_worker(gpointer data)
{
	InfoWorker *worker = data;

	for (;;)
	{
		const char *title;
		PlaybackIdentity identity;
		gboolean has_identity, text;
		gint length, rate, freq, nch;

		g_mutex_lock(&worker->mutex);
		while (!worker->pending)
			g_cond_wait(&worker->cond, &worker->mutex);
		title = worker->title;
		identity = worker->identity;
		has_identity = worker->has_identity;
		text = worker->text;
		length = worker->length;
		rate = worker->rate;
		freq = worker->freq;
		nch = worker->nch;
		worker->pending = FALSE;
		g_mutex_unlock(&worker->mutex);
		if (!title)
			break;
		if (text && has_identity)
			playlist_notify_info_text_set_identity(identity, title);
		else if (text)
			playlist_notify_info_text_set(title);
		else if (has_identity)
			playlist_set_info_identity(identity, (char *) title,
						  length, rate, freq, nch);
		else
			playlist_set_info((char *) title, length, rate, freq,
					  nch);
		g_mutex_lock(&worker->mutex);
		worker->finished = TRUE;
		g_cond_signal(&worker->cond);
		g_mutex_unlock(&worker->mutex);
	}
	return NULL;
}

void info_worker_call_full(InfoWorker *worker, gboolean has_identity,
			   PlaybackIdentity identity, gboolean text,
			   const char *value)
{
	g_mutex_lock(&worker->mutex);
	worker->has_identity = has_identity;
	worker->identity = identity;
	worker->text = text;
	worker->title = value;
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

void info_worker_init(InfoWorker *worker, pthread_t *thread)
{
	memset(worker, 0, sizeof *worker);
	g_mutex_init(&worker->mutex);
	g_cond_init(&worker->cond);
	gint rc = pthread_create(thread, NULL, info_worker, worker);

	g_assert_cmpint(rc, ==, 0);
}

void info_worker_call(InfoWorker *worker, const char *title)
{
	info_worker_call_full(worker, FALSE, (PlaybackIdentity){0, 0}, FALSE,
			      title);
}

void info_worker_call_id(InfoWorker *worker, PlaybackIdentity identity,
			 const char *title)
{
	info_worker_call_full(worker, TRUE, identity, FALSE, title);
}

void info_worker_call_text_id(InfoWorker *worker, PlaybackIdentity identity,
			      const char *text)
{
	info_worker_call_full(worker, TRUE, identity, TRUE, text);
}

void info_worker_free(InfoWorker *worker, pthread_t thread)
{
	g_mutex_lock(&worker->mutex);
	worker->title = NULL;
	worker->pending = TRUE;
	g_cond_signal(&worker->cond);
	g_mutex_unlock(&worker->mutex);
	pthread_join(thread, NULL);
	g_mutex_clear(&worker->mutex);
	g_cond_clear(&worker->cond);
}

/*
 * A decoder thread that carries the identity captured for its playback: a
 * callback from a retired track is rejected even on a live thread, and the
 * same thread delivers again once it carries the new track's identity.
 */
void test_notify_late_decoder_callback_rejected(void)
{
	MetaCapture capture = {0};
	InfoWorker worker;
	pthread_t worker_thread;
	guint listener;
	guint64 first_id, second_id;
	PlaybackIdentity first, second;

	reset_state();
	add_entry("/tmp/a.mp3", "A", 1000);
	add_entry("/tmp/b.mp3", "B", 1000);
	set_current_at(0);
	playlist_notify_playback_start();
	first_id = playlist_notify_playback_id();
	first = playlist_notify_playback_identity();
	listener = playlist_notify_add_metadata_listener(on_metadata, &capture);
	info_worker_init(&worker, &worker_thread);

	info_worker_call_id(&worker, first, "Old");
	g_assert_true(pump_until_count(&capture.count, 1, 500));
	g_assert_true(current_title_is("Old"));

	playlist_set_info("Queued", 1000, 128000, 44100, 2);
	set_current_at(1);
	playlist_notify_playback_start();
	second_id = playlist_notify_playback_id();
	second = playlist_notify_playback_identity();
	g_assert_cmpuint(second_id, !=, first_id);
	pump_for_ms(30);
	g_assert_cmpint(capture.count, ==, 1);
	g_assert_true(current_title_is("B"));

	info_worker_call_id(&worker, first, "Late");
	pump_for_ms(30);
	g_assert_cmpint(capture.count, ==, 1);
	g_assert_true(current_title_is("B"));

	info_worker_call_id(&worker, second, "Fresh");
	g_assert_true(pump_until_count(&capture.count, 2, 500));
	g_assert_cmpuint(capture.events[1].playback_id, ==, second_id);
	g_assert_cmpstr(capture.events[1].title, ==, "Fresh");
	g_assert_true(current_title_is("Fresh"));
	info_worker_free(&worker, worker_thread);
	playlist_notify_remove_metadata_listener(listener);
	meta_capture_free(&capture);
}

/*
 * Seek invalidates updates queued before it, while the first callback after
 * the seek still carries the active identity and is delivered.
 */
void test_notify_seek_invalidates_stale_results(void)
{
	MetaCapture metadata = {0};
	PosCapture positions = {0};
	InfoWorker worker;
	pthread_t worker_thread;
	guint meta_listener, pos_listener;
	guint64 id;
	PlaybackIdentity identity;

	reset_state();
	add_entry("/tmp/a.mp3", "A", 5000);
	set_current_at(0);
	playlist_notify_playback_start();
	id = playlist_notify_playback_id();
	identity = playlist_notify_playback_identity();
	meta_listener = playlist_notify_add_metadata_listener(on_metadata,
							     &metadata);
	pos_listener = playlist_notify_add_position_listener(on_position,
							     &positions);
	info_worker_init(&worker, &worker_thread);

	info_worker_call_id(&worker, identity, "Bound");
	g_assert_true(pump_until_count(&metadata.count, 1, 500));
	g_assert_true(current_title_is("Bound"));

	playlist_set_info("Before seek", 2000, 128000, 44100, 2);
	playlist_notify_playback_position(111);
	playlist_notify_playback_seek();
	g_assert_cmpuint(playlist_notify_playback_id(), ==, id);
	pump_for_ms(150);
	g_assert_cmpint(metadata.count, ==, 1);
	g_assert_cmpint(positions.count, ==, 0);
	g_assert_true(current_title_is("Before seek"));

	info_worker_call_id(&worker, identity, "First after seek");
	g_assert_true(pump_until_count(&metadata.count, 2, 500));
	g_assert_cmpuint(metadata.events[1].playback_id, ==, id);
	g_assert_cmpstr(metadata.events[1].title, ==, "First after seek");
	g_assert_true(current_title_is("First after seek"));

	info_worker_call_id(&worker, identity, "Fresh after seek");
	g_assert_true(pump_until_count(&metadata.count, 3, 500));
	g_assert_cmpstr(metadata.events[2].title, ==, "Fresh after seek");
	g_assert_true(current_title_is("Fresh after seek"));

	playlist_notify_playback_position(222);
	g_assert_true(pump_until_count(&positions.count, 1, 500));
	g_assert_cmpuint(positions.events[0].playback_id, ==, id);
	g_assert_cmpint(positions.events[0].time_ms, ==, 222);
	info_worker_free(&worker, worker_thread);
	playlist_notify_remove_metadata_listener(meta_listener);
	playlist_notify_remove_position_listener(pos_listener);
	meta_capture_free(&metadata);
}
