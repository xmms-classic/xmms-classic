#ifndef ALSA_THRESHOLD_TESTS_H
#define ALSA_THRESHOLD_TESTS_H

#include <pthread.h>
#include <time.h>

static const OutputCoreOps threshold_ops = {
	.write_chunk = alsa_write_chunk,
	.device_buffer_used = alsa_device_buffer_used,
	.wait_writable = alsa_wait_writable,
	.after_drain = alsa_after_drain,
	.pause_begin = alsa_pause_begin,
	.unpause = alsa_unpause,
	.flush_begin = alsa_flush_pcm,
};

static void (*threshold_before_device_delay)(void);
static void (*threshold_after_device_delay)(void);

static int threshold_race_device_buffer_used(void *ctx)
{
	int used;

	if (threshold_before_device_delay)
		threshold_before_device_delay();
	used = alsa_device_buffer_used(ctx);
	if (threshold_after_device_delay)
		threshold_after_device_delay();
	return used;
}

static const OutputCoreOps threshold_race_ops = {
	.write_chunk = alsa_write_chunk,
	.device_buffer_used = threshold_race_device_buffer_used,
	.wait_writable = alsa_wait_writable,
	.after_drain = alsa_after_drain,
	.pause_begin = alsa_pause_begin,
	.unpause = alsa_unpause,
	.flush_begin = alsa_flush_pcm,
};

static void threshold_core_start_mode(AlsaThresholdDevice *device,
				      const OutputCoreOps *ops,
				      gboolean thread)
{
	OutputCoreFormat fmt;
	static char pcm_storage;

	threshold_device = device;
	alsa_cfg_reset(G_MAXINT);
	alsa_can_pause = TRUE;
	alsa_pcm = (snd_pcm_t *) &pcm_storage;
	output_core_format_set(&fmt, 0, 44100, 2, 176400,
			       OUTPUT_SAMPLE_S16, TRUE);
	core = output_core_new(ops, NULL);
	output_core_set_formats(core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(core, 131072, 100000, 0, 8820,
					FALSE, thread));
}

static void threshold_core_start_ops(AlsaThresholdDevice *device,
				     const OutputCoreOps *ops)
{
	threshold_core_start_mode(device, ops, FALSE);
}

static void threshold_core_start(AlsaThresholdDevice *device)
{
	threshold_core_start_ops(device, &threshold_ops);
}

static void threshold_core_start_worker(AlsaThresholdDevice *device)
{
	threshold_core_start_mode(device, &threshold_ops, TRUE);
}

static void threshold_core_stop(AlsaThresholdDevice *device)
{
	output_core_stop(core);
	output_core_destroy(core);
	core = NULL;
	alsa_pcm = NULL;
	alsa_can_pause = FALSE;
	threshold_device = NULL;
	alsa_cfg_clear();
	threshold_device_clear(device);
}

static void check_threshold_eof(int data_len)
{
	AlsaThresholdDevice device;
	char *data = g_malloc(data_len);
	int guard = 0;

	memset(data, 0x5a, data_len);
	threshold_device_init(&device, 44100, 2);
	threshold_core_start(&device);
	g_assert_true(output_core_write(core, data, data_len));
	g_assert_true(output_core_is_prebuffering(core));
	g_assert_false(output_core_pump_once(core));
	g_assert_cmpint(device.queued_bytes, ==, 0);
	g_assert_true(alsa_playing());
	output_core_free(core);
	output_core_free(core);
	g_assert_false(output_core_is_prebuffering(core));
	while (output_core_used(core) > 0 && guard++ < 1000)
		g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(device.queued_bytes, ==, data_len);
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_cmpint(device.starts, ==, 1);
	g_assert_true(alsa_playing());
	g_assert_true(threshold_device_play(&device, device.frame_bytes));
	g_assert_true(alsa_playing());
	g_assert_true(threshold_device_play_all(&device));
	g_assert_cmpint(device.queued_bytes, ==, 0);
	g_assert_cmpint(device.played->len, ==, data_len);
	g_assert_cmpmem(device.played->data, data_len, data, data_len);
	g_assert_false(alsa_playing());
	threshold_core_stop(&device);
	g_free(data);
}

static void test_threshold_short_track_eof(void)
{
	int threshold = (44100 * 500 / 1000 - 44100 * 50 / 1000) * 4;

	check_threshold_eof(1024);
	check_threshold_eof(60000);
	check_threshold_eof(threshold);
	check_threshold_eof(threshold + 4096);
}

static void threshold_drain_final_transfer(void)
{
	int guard = 0;

	threshold_after_device_delay = NULL;
	while (output_core_used(core) > 0 && guard++ < 1000)
		g_assert_true(output_core_pump_once(core));
}

static void check_threshold_final_transfer(int data_len)
{
	AlsaThresholdDevice device;
	char *data = g_malloc(data_len);

	memset(data, 0x5a, data_len);
	threshold_device_init(&device, 44100, 2);
	threshold_core_start_ops(&device, &threshold_race_ops);
	g_assert_true(output_core_write(core, data, data_len));
	output_core_free(core);
	output_core_free(core);
	g_assert_true(alsa_playing());
	threshold_after_device_delay = threshold_drain_final_transfer;
	g_assert_true(alsa_playing());
	g_assert_cmpint(device.queued_bytes, ==, data_len);
	g_assert_cmpint(device.starts, ==, 1);
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_true(alsa_playing());
	g_assert_true(threshold_device_play(&device, device.frame_bytes));
	g_assert_true(alsa_playing());
	g_assert_true(threshold_device_play_all(&device));
	g_assert_false(alsa_playing());
	threshold_core_stop(&device);
	g_free(data);
}

static void test_threshold_final_transfer_playing(void)
{
	int threshold = (44100 * 500 / 1000 - 44100 * 50 / 1000) * 4;

	check_threshold_final_transfer(1024);
	check_threshold_final_transfer(8192);
	check_threshold_final_transfer(8820);
	check_threshold_final_transfer(threshold);
	check_threshold_final_transfer(threshold + 4096);
}

static void check_threshold_final_transfer_output_time(int data_len)
{
	AlsaThresholdDevice device;
	char *data = g_malloc(data_len);
	int written_time;

	memset(data, 0x5a, data_len);
	threshold_device_init(&device, 44100, 2);
	threshold_core_start_ops(&device, &threshold_race_ops);
	g_assert_true(output_core_write(core, data, data_len));
	output_core_free(core);
	output_core_free(core);
	written_time = output_core_written_time(core);
	g_assert_cmpint(alsa_get_output_time(), ==, 0);
	threshold_after_device_delay = threshold_drain_final_transfer;
	g_assert_cmpint(alsa_get_output_time(), <, written_time);
	g_assert_cmpint(device.queued_bytes, ==, data_len);
	g_assert_cmpint(device.starts, ==, 1);
	g_assert_cmpint(alsa_get_output_time(), <, written_time);
	g_assert_true(threshold_device_play(&device, device.frame_bytes));
	g_assert_cmpint(alsa_get_output_time(), <, written_time);
	g_assert_true(threshold_device_play_all(&device));
	g_assert_cmpint(alsa_get_output_time(), ==, written_time);
	g_assert_false(alsa_playing());
	threshold_core_stop(&device);
	g_free(data);
}

static void test_threshold_final_transfer_output_time(void)
{
	int threshold = (44100 * 500 / 1000 - 44100 * 50 / 1000) * 4;

	check_threshold_final_transfer_output_time(1024);
	check_threshold_final_transfer_output_time(8192);
	check_threshold_final_transfer_output_time(8820);
	check_threshold_final_transfer_output_time(threshold);
	check_threshold_final_transfer_output_time(threshold + 4096);
}

static void check_threshold_start_failure(int failures)
{
	AlsaThresholdDevice device;
	char data[1024];

	memset(data, 0x5a, sizeof data);
	threshold_device_init(&device, 44100, 2);
	device.start_failures = failures;
	threshold_core_start(&device);
	g_assert_true(output_core_write(core, data, sizeof data));
	output_core_free(core);
	output_core_free(core);
	if (failures > 1)
		g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
				      "*alsa_after_drain()*");
	g_assert_true(output_core_pump_once(core));
	if (failures > 1)
		g_test_assert_expected_messages();
	g_assert_cmpint(device.start_calls, ==, 2);
	if (failures > 1)
	{
		g_assert_true(output_core_failed(core));
		g_assert_false(output_core_is_going(core));
		g_assert_cmpint(device.state, ==, SND_PCM_STATE_SETUP);
		g_assert_cmpint(device.queued_bytes, ==, 0);
		g_assert_false(alsa_playing());
		g_assert_cmpint(alsa_get_output_time(), ==, -2);
	}
	else
	{
		g_assert_false(output_core_failed(core));
		g_assert_true(output_core_is_going(core));
		g_assert_cmpint(device.starts, ==, 1);
		g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
		g_assert_cmpint(device.queued_bytes, ==, (int) sizeof data);
		g_assert_true(alsa_playing());
		g_assert_true(threshold_device_play_all(&device));
		g_assert_false(alsa_playing());
	}
	threshold_core_stop(&device);
}

static void test_threshold_start_failure(void)
{
	check_threshold_start_failure(1);
	check_threshold_start_failure(100);
}

typedef struct
{
	pthread_mutex_t lock;
	pthread_cond_t cond;
	gboolean waiting;
	gboolean release;
	gboolean flush_done;
} ThresholdFlushRace;

static ThresholdFlushRace *threshold_flush_race;

static void threshold_flush_deadline(struct timespec *deadline)
{
	gint64 end = g_get_real_time() + 2 * G_TIME_SPAN_SECOND;

	deadline->tv_sec = end / G_USEC_PER_SEC;
	deadline->tv_nsec = (end % G_USEC_PER_SEC) * 1000;
}

static void threshold_flush_start_hook(void)
{
	ThresholdFlushRace *race = threshold_flush_race;

	pthread_mutex_lock(&race->lock);
	race->waiting = TRUE;
	pthread_cond_broadcast(&race->cond);
	while (!race->release)
		pthread_cond_wait(&race->cond, &race->lock);
	pthread_mutex_unlock(&race->lock);
}

static gpointer threshold_flush_thread(gpointer data)
{
	ThresholdFlushRace *race = data;

	alsa_flush(1000);
	pthread_mutex_lock(&race->lock);
	race->flush_done = TRUE;
	pthread_cond_broadcast(&race->cond);
	pthread_mutex_unlock(&race->lock);
	return NULL;
}

static void test_threshold_concurrent_flush_failure(void)
{
	AlsaThresholdDevice device;
	ThresholdFlushRace race = { 0 };
	char data[1024];
	GThread *flush;
	struct timespec deadline;
	gint64 end;

	memset(data, 0x5a, sizeof data);
	pthread_mutex_init(&race.lock, NULL);
	pthread_cond_init(&race.cond, NULL);
	threshold_device_init(&device, 44100, 2);
	device.start_failures = 100;
	threshold_flush_race = &race;
	threshold_before_start_hook = threshold_flush_start_hook;
	threshold_core_start_worker(&device);
	g_assert_true(output_core_write(core, data, sizeof data));
	output_core_free(core);
	output_core_free(core);
	pthread_mutex_lock(&race.lock);
	threshold_flush_deadline(&deadline);
	while (!race.waiting)
		g_assert_cmpint(pthread_cond_timedwait(&race.cond, &race.lock,
						       &deadline), !=, ETIMEDOUT);
	pthread_mutex_unlock(&race.lock);
	flush = g_thread_new("alsa-flush", threshold_flush_thread, &race);
	end = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
	while (!output_core_flush_pending(core) &&
	       g_get_monotonic_time() < end)
		g_usleep(1000);
	g_assert_true(output_core_flush_pending(core));
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*alsa_after_drain()*");
	pthread_mutex_lock(&race.lock);
	race.release = TRUE;
	pthread_cond_broadcast(&race.cond);
	threshold_flush_deadline(&deadline);
	while (!race.flush_done)
		g_assert_cmpint(pthread_cond_timedwait(&race.cond, &race.lock,
						       &deadline), !=, ETIMEDOUT);
	pthread_mutex_unlock(&race.lock);
	g_thread_join(flush);
	g_test_assert_expected_messages();
	g_assert_true(output_core_failed(core));
	g_assert_false(output_core_is_going(core));
	g_assert_false(output_core_flush_pending(core));
	g_assert_cmpint(alsa_get_output_time(), ==, -2);
	threshold_before_start_hook = NULL;
	threshold_flush_race = NULL;
	threshold_core_stop(&device);
	pthread_mutex_destroy(&race.lock);
	pthread_cond_destroy(&race.cond);
}

static void threshold_transfer_mid_query(void)
{
	threshold_before_device_delay = NULL;
	g_assert_true(output_core_pump_once(core));
}

static void test_threshold_transfer_mid_query_time(void)
{
	AlsaThresholdDevice device;
	char data[44100];
	int guard = 0;

	memset(data, 0x5a, sizeof data);
	threshold_device_init(&device, 44100, 2);
	threshold_core_start_ops(&device, &threshold_race_ops);
	g_assert_true(output_core_write(core, data, sizeof data));
	output_core_free(core);
	output_core_free(core);
	while (output_core_used(core) > 0 && guard++ < 100)
		g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(device.queued_bytes, ==, (int) sizeof data);
	g_assert_cmpint(device.starts, ==, 1);
	g_assert_true(threshold_device_play(&device, 17640));
	g_assert_cmpint(device.queued_bytes, ==, 26460);
	g_assert_cmpint(alsa_get_output_time(), ==, 100);

	g_assert_true(output_core_write(core, data, 8820));
	threshold_before_device_delay = threshold_transfer_mid_query;
	g_assert_cmpint(alsa_get_output_time(), ==, 100);
	threshold_before_device_delay = NULL;
	g_assert_cmpint(alsa_get_output_time(), ==, 100);
	g_assert_cmpint(device.queued_bytes, ==, 35280);
	g_assert_true(alsa_playing());
	threshold_core_stop(&device);
}

static void fail_probe_reports_failure(void)
{
	g_assert_cmpint(alsa_get_output_time(), ==, -2);
	g_assert_false(alsa_playing());
	g_assert_true(output_core_failed(core));
	g_assert_false(output_core_is_going(core));
	g_assert_true(output_core_flush_pending(core));
}

static void test_fail_publication_reports_failure(void)
{
	AlsaThresholdDevice device;
	char data[35280];
	int guard = 0;

	memset(data, 0x5a, sizeof data);
	threshold_device_init(&device, 44100, 2);
	threshold_core_start(&device);
	g_assert_true(output_core_write(core, data, sizeof data));
	output_core_free(core);
	output_core_free(core);
	while (output_core_used(core) > 0 && guard++ < 100)
		g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(device.starts, ==, 1);
	g_assert_true(threshold_device_play(&device, 17640));
	g_assert_cmpint(alsa_get_output_time(), ==, 100);
	g_assert_true(alsa_playing());

	output_core_flush(core, 1000, TRUE, TRUE, TRUE);
	g_assert_true(output_core_flush_pending(core));

	output_core_fail_probe = fail_probe_reports_failure;
	output_core_fail(core);
	output_core_fail_probe = NULL;

	g_assert_cmpint(alsa_get_output_time(), ==, -2);
	g_assert_false(alsa_playing());
	g_assert_false(output_core_flush_pending(core));
	threshold_core_stop(&device);
}

static void test_threshold_transition(void)
{
	AlsaThresholdDevice device;
	char old_data[79380];
	char new_data[1024];
	int guard = 0;

	memset(old_data, 0x31, sizeof old_data);
	memset(new_data, 0x62, sizeof new_data);
	threshold_device_init(&device, 44100, 2);
	threshold_core_start(&device);
	g_assert_true(output_core_write(core, old_data, sizeof old_data));
	output_core_free(core);
	output_core_free(core);
	while (output_core_used(core) > 0 && guard++ < 1000)
		g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_cmpint(device.queued_bytes, ==, (int) sizeof old_data);
	g_assert_true(threshold_device_play_all(&device));
	g_assert_cmpint(device.played->len, ==, (int) sizeof old_data);
	g_assert_cmpmem(device.played->data, sizeof old_data,
			old_data, sizeof old_data);
	output_core_flush(core, 1000, FALSE, TRUE, TRUE);
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_PREPARED);
	g_assert_cmpint(device.queued_bytes, ==, 0);
	g_assert_true(output_core_is_prebuffering(core));
	g_assert_true(output_core_write(core, new_data, sizeof new_data));
	output_core_free(core);
	output_core_free(core);
	guard = 0;
	while (output_core_used(core) > 0 && guard++ < 1000)
		g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_cmpint(device.starts, ==, 2);
	g_assert_cmpint(device.queued_bytes, ==, (int) sizeof new_data);
	g_assert_true(threshold_device_play_all(&device));
	g_assert_cmpint(device.played->len, ==, (int)(sizeof old_data +
						      sizeof new_data));
	g_assert_cmpmem(device.played->data, sizeof old_data,
			old_data, sizeof old_data);
	g_assert_cmpmem(device.played->data + sizeof old_data,
			sizeof new_data, new_data, sizeof new_data);
	threshold_core_stop(&device);
}


#endif
