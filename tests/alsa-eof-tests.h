#ifndef ALSA_EOF_TESTS_H
#define ALSA_EOF_TESTS_H

#include "alsa-threshold-fixture.h"

/* Uses threshold_core_start() from alsa-threshold-tests.h. */

static void test_short_tail_holds_position(void)
{
	AlsaThresholdDevice device;
	char tail[176];
	int guard = 0;

	memset(tail, 0x5a, sizeof tail);
	threshold_device_init(&device, 44100, 2);
	threshold_core_start(&device);
	output_core_flush(core, 1000, FALSE, TRUE, TRUE);
	output_core_set_prebuffer(core, FALSE);
	g_assert_true(output_core_write(core, tail, sizeof tail));
	while (output_core_used(core) > 0 && guard++ < 100)
		g_assert_true(output_core_pump_once(core));
	/* A queued one-ms tail holds the position below the written clock. */
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_cmpint(device.queued_bytes, ==, (int) sizeof tail);
	g_assert_cmpint(alsa_get_written_time(), ==, 1000);
	g_assert_cmpint(alsa_get_output_time(), ==, 999);
	g_assert_true(alsa_playing());
	g_assert_true(threshold_device_play_all(&device));
	g_assert_false(alsa_playing());
	g_assert_cmpint(alsa_get_output_time(), ==, 1000);
	threshold_core_stop(&device);
}

/* Plugin-backed PCMs report underrun from avail_update; snd_pcm_delay
   alone can keep a stale positive delay with state still RUNNING. */
static void stale_running_drain_scenario(gboolean time_first)
{
	AlsaThresholdDevice device;
	char data[44100];
	int guard = 0;

	memset(data, 0x5a, sizeof data);
	threshold_device_init(&device, 44100, 2);
	device.stale_running_until_avail = TRUE;
	threshold_core_start(&device);
	g_assert_true(output_core_write(core, data, sizeof data));
	output_core_free(core);
	output_core_free(core);
	while (output_core_used(core) > 0 && guard++ < 100)
		g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_true(threshold_device_play_all(&device));
	g_assert_cmpint(device.queued_bytes, ==, 0);
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	device.delay_frames = 3500;

	if (time_first)
		g_assert_cmpint(alsa_get_output_time(), ==,
				alsa_get_written_time());
	else
		g_assert_false(alsa_playing());
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_XRUN);
	device.delay_frames = 0;
	g_assert_false(alsa_playing());
	g_assert_cmpint(alsa_get_output_time(), ==, alsa_get_written_time());
	threshold_core_stop(&device);
}

static void test_stale_running_delay_drains_on_avail_update(void)
{
	stale_running_drain_scenario(FALSE);
	stale_running_drain_scenario(TRUE);
}

static void test_paused_drain_reports_playing(void)
{
	AlsaThresholdDevice device;
	char data[44100];
	int guard = 0;

	memset(data, 0x5a, sizeof data);
	threshold_device_init(&device, 44100, 2);
	threshold_core_start(&device);
	g_assert_true(output_core_write(core, data, sizeof data));
	output_core_free(core);
	output_core_free(core);
	while (output_core_used(core) > 0 && guard++ < 100)
		g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_true(threshold_device_play(&device, 17640));
	g_assert_cmpint(alsa_get_output_time(), ==, 100);

	alsa_pause(TRUE);
	g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_PAUSED);
	g_assert_cmpint(device.queued_bytes, ==, 26460);
	/* Paused with retained device audio never reports completion. */
	g_assert_true(alsa_playing());
	g_assert_cmpint(alsa_get_output_time(), ==, 100);

	alsa_pause(FALSE);
	g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_true(alsa_playing());
	g_assert_true(threshold_device_play_all(&device));
	g_assert_false(alsa_playing());
	g_assert_cmpint(alsa_get_output_time(), ==, 250);

	threshold_core_stop(&device);
}

typedef struct
{
	pthread_mutex_t lock;
	pthread_cond_t cond;
	gboolean entered;
	gboolean release;
} HeldTransfer;

static HeldTransfer *held_transfer;

static int held_write_chunk(void *ctx, const char *buf, int len)
{
	HeldTransfer *t = held_transfer;
	int written;

	pthread_mutex_lock(&t->lock);
	t->entered = TRUE;
	pthread_cond_broadcast(&t->cond);
	while (!t->release)
		pthread_cond_wait(&t->cond, &t->lock);
	pthread_mutex_unlock(&t->lock);
	written = alsa_write_chunk(ctx, buf, len);
	return written;
}

static const OutputCoreOps held_ops = {
	.write_chunk = held_write_chunk,
	.device_buffer_used = alsa_device_buffer_used,
	.wait_writable = alsa_wait_writable,
	.after_drain = alsa_after_drain,
	.pause_begin = alsa_pause_begin,
	.unpause = alsa_unpause,
	.flush_begin = alsa_flush_pcm,
};

static gpointer held_pump_thread(gpointer data)
{
	(void) data;
	while (output_core_used(core) > 0)
		if (!output_core_pump_once(core))
			g_usleep(1000);
	return NULL;
}

/* A seek(1) with a one-ms tail held inside the device: the transfer
   prevents sample acceptance, so the exhausted fallback answers, and it
   must keep the position below the written clock instead of publishing
   the stale flush position as EOF. */
static void test_stale_fallback_holds_position(void)
{
	AlsaThresholdDevice device;
	HeldTransfer transfer = { 0 };
	char tail[176];
	GThread *pump;
	struct timespec deadline;
	gint64 end;

	memset(tail, 0x5a, sizeof tail);
	pthread_mutex_init(&transfer.lock, NULL);
	pthread_cond_init(&transfer.cond, NULL);
	held_transfer = &transfer;
	threshold_device_init(&device, 44100, 2);
	threshold_core_start_ops(&device, &held_ops);
	output_core_flush(core, 1000, FALSE, TRUE, TRUE);
	output_core_set_prebuffer(core, FALSE);
	g_assert_true(output_core_write(core, tail, sizeof tail));

	pump = g_thread_new("held-pump", held_pump_thread, NULL);
	end = g_get_real_time() + 2 * G_TIME_SPAN_SECOND;
	deadline.tv_sec = end / G_USEC_PER_SEC;
	deadline.tv_nsec = (end % G_USEC_PER_SEC) * 1000;
	pthread_mutex_lock(&transfer.lock);
	while (!transfer.entered)
		g_assert_cmpint(pthread_cond_timedwait(&transfer.cond,
						       &transfer.lock,
						       &deadline), !=,
				ETIMEDOUT);
	pthread_mutex_unlock(&transfer.lock);
	g_assert_cmpint(alsa_get_output_time(), ==, 999);
	g_assert_cmpint(alsa_get_written_time(), ==, 1000);
	g_assert_true(alsa_playing());

	pthread_mutex_lock(&transfer.lock);
	transfer.release = TRUE;
	pthread_cond_broadcast(&transfer.cond);
	pthread_mutex_unlock(&transfer.lock);
	g_thread_join(pump);
	g_assert_cmpint(device.queued_bytes, ==, (int) sizeof tail);
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_true(alsa_playing());
	g_assert_true(threshold_device_play_all(&device));
	g_assert_false(alsa_playing());
	g_assert_cmpint(alsa_get_output_time(), ==, 1000);
	threshold_core_stop(&device);
	held_transfer = NULL;
	pthread_mutex_destroy(&transfer.lock);
	pthread_cond_destroy(&transfer.cond);
}

/* A pause before the first accepted sample after a short seek: the tail
   stays queued, the stored fallback keeps the position below the written
   clock, and the resumed drain completes genuinely. */
static void test_paused_tail_holds_position(void)
{
	AlsaThresholdDevice device;
	char tail[176];
	int guard = 0;

	memset(tail, 0x5a, sizeof tail);
	threshold_device_init(&device, 44100, 2);
	threshold_core_start(&device);
	output_core_flush(core, 1000, FALSE, TRUE, TRUE);
	output_core_set_prebuffer(core, FALSE);
	g_assert_true(output_core_write(core, tail, sizeof tail));
	alsa_pause(TRUE);
	g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_PREPARED);
	g_assert_cmpint(alsa_get_written_time(), ==, 1000);
	g_assert_cmpint(alsa_get_output_time(), ==, 999);
	g_assert_cmpint(alsa_get_output_time(), ==, 999);
	g_assert_true(alsa_playing());

	alsa_pause(FALSE);
	g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_cmpint(device.queued_bytes, ==, (int) sizeof tail);
	g_assert_true(alsa_playing());
	g_assert_true(threshold_device_play_all(&device));
	g_assert_false(alsa_playing());
	g_assert_cmpint(alsa_get_output_time(), ==, 1000);
	threshold_core_stop(&device);
}

#endif
