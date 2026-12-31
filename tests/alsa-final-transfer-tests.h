#ifndef ALSA_FINAL_TRANSFER_TESTS_H
#define ALSA_FINAL_TRANSFER_TESTS_H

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

#endif
