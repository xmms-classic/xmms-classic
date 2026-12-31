#ifndef ALSA_THRESHOLD_TESTS_H
#define ALSA_THRESHOLD_TESTS_H

static const OutputCoreOps threshold_ops = {
	.write_chunk = alsa_write_chunk,
	.device_buffer_used = alsa_device_buffer_used,
	.wait_writable = alsa_wait_writable,
	.after_drain = alsa_after_drain,
	.pause_begin = alsa_pause_begin,
	.unpause = alsa_unpause,
	.flush_begin = alsa_flush_pcm,
};

static void threshold_core_start(AlsaThresholdDevice *device)
{
	OutputCoreFormat fmt;
	static char pcm_storage;

	threshold_device = device;
	alsa_cfg_reset(G_MAXINT);
	alsa_can_pause = TRUE;
	alsa_pcm = (snd_pcm_t *) &pcm_storage;
	output_core_format_set(&fmt, 0, 44100, 2, 176400,
			       OUTPUT_SAMPLE_S16, TRUE);
	core = output_core_new(&threshold_ops, NULL);
	output_core_set_formats(core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(core, 131072, 100000, 0, 8820,
					FALSE, FALSE));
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
