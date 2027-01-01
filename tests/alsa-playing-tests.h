#ifndef ALSA_PLAYING_TESTS_H
#define ALSA_PLAYING_TESTS_H

#include <errno.h>
#include <pthread.h>
#include <time.h>

static void complete_unpause_in_hook(void)
{
	alsa_after_snapshot_hook = NULL;
	g_assert_true(output_core_pause_tick(core));
}

static void test_pending_resume_snapshot_race(void)
{
	OutputCoreFormat fmt;
	char data[256];
	char pcm_storage;
	int guard = 0;

	memset(data, 0x6b, sizeof data);
	alsa_cfg_reset(G_MAXINT);
	alsa_can_pause = TRUE;
	alsa_pcm = (snd_pcm_t *) &pcm_storage;
	threshold_device = NULL;
	resume_pcm_state = SND_PCM_STATE_RUNNING;
	resume_prepared_bytes = 0;
	resume_written_len = 0;
	resume_device_bytes = -1;
	output_core_format_set(&fmt, 0, 44100, 2, 176400,
			       OUTPUT_SAMPLE_S16, TRUE);
	core = output_core_new(&resume_ops, NULL);
	output_core_set_formats(core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(core, 4096, 0, 0, 64, FALSE, FALSE));
	g_assert_true(output_core_write(core, data, sizeof data));
	g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(resume_written_len, ==, 64);
	alsa_pause(TRUE);
	g_assert_true(output_core_pump_once(core));
	/* Paused with queued audio holds the pipeline: not completion. */
	g_assert_true(alsa_playing());
	alsa_pause(FALSE);
	alsa_after_snapshot_hook = complete_unpause_in_hook;
	g_assert_true(alsa_playing());
	g_assert_null(alsa_after_snapshot_hook);
	g_assert_false(output_core_unpause_pending(core));
	g_assert_cmpint(resume_pcm_state, ==, SND_PCM_STATE_RUNNING);
	while (output_core_used(core) > 0 && guard++ < 100)
		g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(resume_written_len, ==, (int) sizeof data);
	g_assert_cmpmem(resume_written, sizeof data, data, sizeof data);
	output_core_stop(core);
	output_core_destroy(core);
	core = NULL;
	alsa_pcm = NULL;
	alsa_can_pause = FALSE;
	alsa_cfg_clear();
}

typedef struct
{
	pthread_mutex_t lock;
	pthread_cond_t cond;
	int phase;
	int expected;
	int observed;
	int target;
	int active;
	gboolean ready;
	gboolean stop;
	gboolean mismatch;
} PlayingObserver;

static void playing_deadline(struct timespec *deadline)
{
	gint64 end = g_get_real_time() + 2 * G_TIME_SPAN_SECOND;

	deadline->tv_sec = end / G_USEC_PER_SEC;
	deadline->tv_nsec = (end % G_USEC_PER_SEC) * 1000;
}

static gpointer playing_observer(gpointer data)
{
	PlayingObserver *observer = data;

	pthread_mutex_lock(&observer->lock);
	observer->ready = TRUE;
	pthread_cond_broadcast(&observer->cond);
	while (!observer->stop)
	{
		while (!observer->stop && observer->phase == 0)
			pthread_cond_wait(&observer->cond, &observer->lock);
		if (observer->stop)
			break;
		int phase = observer->phase;
		int expected = observer->expected;
		observer->active++;
		pthread_mutex_unlock(&observer->lock);
		int playing = alsa_playing();
		pthread_mutex_lock(&observer->lock);
		observer->active--;
		if (observer->phase == phase)
		{
			if (playing != expected)
				observer->mismatch = TRUE;
			else if (observer->observed < observer->target)
				observer->observed++;
		}
		pthread_cond_broadcast(&observer->cond);
	}
	pthread_mutex_unlock(&observer->lock);
	return NULL;
}

static void observe_idle(PlayingObserver *observer)
{
	pthread_mutex_lock(&observer->lock);
	observer->phase = 0;
	pthread_cond_broadcast(&observer->cond);
	while (observer->active > 0)
		pthread_cond_wait(&observer->cond, &observer->lock);
	observer->observed = 0;
	pthread_mutex_unlock(&observer->lock);
}

static void observe_phase(PlayingObserver *observer, int phase,
			  int expected)
{
	struct timespec deadline;

	playing_deadline(&deadline);
	pthread_mutex_lock(&observer->lock);
	observer->phase = phase;
	observer->expected = expected;
	observer->observed = 0;
	observer->target = 32;
	pthread_cond_broadcast(&observer->cond);
	while (!observer->mismatch && observer->observed < observer->target &&
	       pthread_cond_timedwait(&observer->cond, &observer->lock,
				      &deadline) != ETIMEDOUT)
	{
	}
	g_assert_false(observer->mismatch);
	g_assert_cmpint(observer->observed, >=, observer->target);
	pthread_mutex_unlock(&observer->lock);
}

static void test_threaded_playing_pause_snapshot(void)
{
	OutputCoreFormat fmt;
	PlayingObserver observer = { 0 };
	char data[256];
	char pcm_storage;
	GThread *thread;
	struct timespec deadline;
	int guard = 0;

	memset(data, 0x3c, sizeof data);
	pthread_mutex_init(&observer.lock, NULL);
	pthread_cond_init(&observer.cond, NULL);
	alsa_cfg_reset(G_MAXINT);
	alsa_can_pause = TRUE;
	alsa_pcm = (snd_pcm_t *) &pcm_storage;
	threshold_device = NULL;
	resume_pcm_state = SND_PCM_STATE_RUNNING;
	resume_prepared_bytes = 0;
	resume_written_len = 0;
	resume_device_bytes = -1;
	output_core_format_set(&fmt, 0, 44100, 2, 176400,
			       OUTPUT_SAMPLE_S16, TRUE);
	core = output_core_new(&resume_ops, NULL);
	output_core_set_formats(core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(core, 4096, 0, 0, 64, FALSE, FALSE));
	g_assert_true(output_core_write(core, data, sizeof data));
	g_assert_true(output_core_pump_once(core));
	thread = g_thread_new("alsa-playing", playing_observer, &observer);
	playing_deadline(&deadline);
	pthread_mutex_lock(&observer.lock);
	while (!observer.ready &&
	       pthread_cond_timedwait(&observer.cond, &observer.lock,
				      &deadline) != ETIMEDOUT)
	{
	}
	g_assert_true(observer.ready);
	pthread_mutex_unlock(&observer.lock);
	observe_phase(&observer, 1, TRUE);
	observe_idle(&observer);
	alsa_pause(TRUE);
	g_assert_true(output_core_pump_once(core));
	/* Paused with queued audio reports playing, not completion. */
	observe_phase(&observer, 2, TRUE);
	observe_idle(&observer);
	alsa_pause(FALSE);
	g_assert_true(output_core_pump_once(core));
	observe_phase(&observer, 3, TRUE);
	observe_idle(&observer);
	pthread_mutex_lock(&observer.lock);
	observer.stop = TRUE;
	pthread_cond_broadcast(&observer.cond);
	pthread_mutex_unlock(&observer.lock);
	g_thread_join(thread);
	pthread_mutex_destroy(&observer.lock);
	pthread_cond_destroy(&observer.cond);
	while (output_core_used(core) > 0 && guard++ < 100)
		g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(resume_written_len, ==, (int) sizeof data);
	g_assert_cmpmem(resume_written, sizeof data, data, sizeof data);
	output_core_stop(core);
	output_core_destroy(core);
	core = NULL;
	alsa_pcm = NULL;
	alsa_can_pause = FALSE;
	alsa_cfg_clear();
}


#endif
