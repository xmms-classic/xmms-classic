#include "playlist-notify-test.h"

typedef struct
{
	GMutex mutex;
	GCond cond;
	gboolean pending;
	gboolean finished;
	const char *title;
	gint length, rate, freq, nch;
}
InfoWorker;

static gpointer info_worker(gpointer data)
{
	InfoWorker *worker = data;

	for (;;)
	{
		const char *title;
		gint length, rate, freq, nch;

		g_mutex_lock(&worker->mutex);
		while (!worker->pending)
			g_cond_wait(&worker->cond, &worker->mutex);
		title = worker->title;
		length = worker->length;
		rate = worker->rate;
		freq = worker->freq;
		nch = worker->nch;
		worker->pending = FALSE;
		g_mutex_unlock(&worker->mutex);
		if (!title)
			break;
		playlist_set_info((char *) title, length, rate, freq, nch);
		g_mutex_lock(&worker->mutex);
		worker->finished = TRUE;
		g_cond_signal(&worker->cond);
		g_mutex_unlock(&worker->mutex);
	}
	return NULL;
}

static void info_worker_init(InfoWorker *worker, pthread_t *thread)
{
	memset(worker, 0, sizeof *worker);
	g_mutex_init(&worker->mutex);
	g_cond_init(&worker->cond);
	gint rc = pthread_create(thread, NULL, info_worker, worker);

	g_assert_cmpint(rc, ==, 0);
}

static void info_worker_call(InfoWorker *worker, const char *title)
{
	g_mutex_lock(&worker->mutex);
	worker->title = title;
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

static void info_worker_free(InfoWorker *worker, pthread_t thread)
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

void test_notify_late_decoder_callback_rejected(void)
{
	MetaCapture capture = {0};
	InfoWorker worker, fresh;
	pthread_t worker_thread, fresh_thread;
	guint listener;
	guint64 first_id, second_id;

	reset_state();
	add_entry("/tmp/a.mp3", "A", 1000);
	add_entry("/tmp/b.mp3", "B", 1000);
	set_current_at(0);
	playlist_notify_playback_start();
	first_id = playlist_notify_playback_id();
	listener = playlist_notify_add_metadata_listener(on_metadata, &capture);
	info_worker_init(&worker, &worker_thread);

	info_worker_call(&worker, "Old");
	g_assert_true(pump_until_count(&capture.count, 1, 500));
	g_assert_true(current_title_is("Old"));

	playlist_set_info("Queued", 1000, 128000, 44100, 2);
	set_current_at(1);
	playlist_notify_playback_start();
	second_id = playlist_notify_playback_id();
	g_assert_cmpuint(second_id, !=, first_id);
	pump_for_ms(30);
	g_assert_cmpint(capture.count, ==, 1);
	g_assert_true(current_title_is("B"));

	info_worker_call(&worker, "Late");
	pump_for_ms(30);
	g_assert_cmpint(capture.count, ==, 1);
	g_assert_true(current_title_is("B"));

	info_worker_init(&fresh, &fresh_thread);
	info_worker_call(&fresh, "Fresh");
	g_assert_true(pump_until_count(&capture.count, 2, 500));
	g_assert_cmpuint(capture.events[1].playback_id, ==, second_id);
	g_assert_cmpstr(capture.events[1].title, ==, "Fresh");
	g_assert_true(current_title_is("Fresh"));
	info_worker_free(&worker, worker_thread);
	info_worker_free(&fresh, fresh_thread);
	playlist_notify_remove_metadata_listener(listener);
	meta_capture_free(&capture);
}

void test_notify_seek_invalidates_stale_results(void)
{
	MetaCapture metadata = {0};
	PosCapture positions = {0};
	InfoWorker worker;
	pthread_t worker_thread;
	guint meta_listener, pos_listener;
	guint64 id;

	reset_state();
	add_entry("/tmp/a.mp3", "A", 5000);
	set_current_at(0);
	playlist_notify_playback_start();
	id = playlist_notify_playback_id();
	meta_listener = playlist_notify_add_metadata_listener(on_metadata,
							     &metadata);
	pos_listener = playlist_notify_add_position_listener(on_position,
							     &positions);
	info_worker_init(&worker, &worker_thread);

	info_worker_call(&worker, "Bound");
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

	info_worker_call(&worker, "Late after seek");
	pump_for_ms(30);
	g_assert_cmpint(metadata.count, ==, 1);
	g_assert_true(current_title_is("Before seek"));

	info_worker_call(&worker, "Fresh after seek");
	g_assert_true(pump_until_count(&metadata.count, 2, 500));
	g_assert_cmpuint(metadata.events[1].playback_id, ==, id);
	g_assert_cmpstr(metadata.events[1].title, ==, "Fresh after seek");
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

