#ifndef ALSA_PLAYING_TESTS_H
#define ALSA_PLAYING_TESTS_H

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
	g_assert_false(alsa_playing());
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
	GMutex lock;
	GCond cond;
	int phase;
	int expected;
	int observed;
	int target;
	gboolean ready;
	gboolean stop;
	gboolean mismatch;
} PlayingObserver;

static gpointer playing_observer(gpointer data)
{
	PlayingObserver *observer = data;

	g_mutex_lock(&observer->lock);
	observer->ready = TRUE;
	g_cond_broadcast(&observer->cond);
	while (!observer->stop)
	{
		while (!observer->stop && observer->phase == 0)
			g_cond_wait(&observer->cond, &observer->lock);
		if (observer->stop)
			break;
		int phase = observer->phase;
		int expected = observer->expected;
		g_mutex_unlock(&observer->lock);
		int playing = alsa_playing();
		g_mutex_lock(&observer->lock);
		if (observer->phase == phase)
		{
			if (playing != expected)
				observer->mismatch = TRUE;
			else if (observer->observed < observer->target)
				observer->observed++;
			g_cond_broadcast(&observer->cond);
		}
	}
	g_mutex_unlock(&observer->lock);
	return NULL;
}

static void observe_idle(PlayingObserver *observer)
{
	g_mutex_lock(&observer->lock);
	observer->phase = 0;
	observer->observed = 0;
	g_cond_broadcast(&observer->cond);
	g_mutex_unlock(&observer->lock);
}

static void observe_phase(PlayingObserver *observer, int phase,
			  int expected)
{
	gint64 deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;

	g_mutex_lock(&observer->lock);
	observer->phase = phase;
	observer->expected = expected;
	observer->observed = 0;
	observer->target = 32;
	g_cond_broadcast(&observer->cond);
	while (!observer->mismatch && observer->observed < observer->target &&
	       g_cond_wait_until(&observer->cond, &observer->lock, deadline))
	{
	}
	g_assert_false(observer->mismatch);
	g_assert_cmpint(observer->observed, >=, observer->target);
	g_mutex_unlock(&observer->lock);
}

static void test_threaded_playing_pause_snapshot(void)
{
	OutputCoreFormat fmt;
	PlayingObserver observer = { 0 };
	char data[256];
	char pcm_storage;
	GThread *thread;
	gint64 deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
	int guard = 0;

	memset(data, 0x3c, sizeof data);
	g_mutex_init(&observer.lock);
	g_cond_init(&observer.cond);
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
	g_mutex_lock(&observer.lock);
	while (!observer.ready &&
	       g_cond_wait_until(&observer.cond, &observer.lock, deadline))
	{
	}
	g_assert_true(observer.ready);
	g_mutex_unlock(&observer.lock);
	observe_phase(&observer, 1, TRUE);
	observe_idle(&observer);
	alsa_pause(TRUE);
	g_assert_true(output_core_pump_once(core));
	observe_phase(&observer, 2, FALSE);
	observe_idle(&observer);
	alsa_pause(FALSE);
	g_assert_true(output_core_pump_once(core));
	observe_phase(&observer, 3, TRUE);
	observe_idle(&observer);
	g_mutex_lock(&observer.lock);
	observer.stop = TRUE;
	g_cond_broadcast(&observer.cond);
	g_mutex_unlock(&observer.lock);
	g_thread_join(thread);
	g_mutex_clear(&observer.lock);
	g_cond_clear(&observer.cond);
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
