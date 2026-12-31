#ifndef ALSA_LOSS_TESTS_H
#define ALSA_LOSS_TESTS_H

#include "alsa-threshold-fixture.h"

/* Uses threshold_core_start() from alsa-threshold-tests.h. */

/* A dropped device with the software ring already empty: no write can
   discover the loss, so the terminal report must publish failure instead
   of stalling the drain forever. */
static void test_dropped_empty_ring_reports_failure(void)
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
	g_assert_cmpint(device.queued_bytes, ==, (int) sizeof data);
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_true(alsa_playing());

	threshold_device_drop(&device);
	g_assert_cmpint(alsa_get_output_time(), ==, -2);
	g_assert_true(output_core_failed(core));
	g_assert_false(output_core_is_going(core));
	g_assert_false(alsa_playing());
	threshold_core_stop(&device);
}

/* The device vanishes during the final drain with its tail still
   unplayed: the terminal report must reach the failure path instead of
   reporting playback forever. */
static void test_disconnected_final_drain_reports_failure(void)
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
	g_assert_cmpint(device.queued_bytes, ==, (int) sizeof data);
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_true(threshold_device_play(&device, 17640));
	g_assert_cmpint(alsa_get_output_time(), ==, 100);
	g_assert_true(alsa_playing());

	threshold_device_disconnect(&device);
	g_assert_cmpint(alsa_get_output_time(), ==, -2);
	g_assert_true(output_core_failed(core));
	g_assert_false(output_core_is_going(core));
	g_assert_false(alsa_playing());
	threshold_core_stop(&device);
}

/* A transient delay failure stays an unknown estimate: the position
   freezes and the core keeps playing, without publishing failure. */
static void test_temporary_unavailable_still_freezes(void)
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
	g_assert_cmpint(device.queued_bytes, ==, (int) sizeof data);
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_true(threshold_device_play(&device, 17640));
	g_assert_cmpint(alsa_get_output_time(), ==, 100);

	device.delay_errno = -EAGAIN;
	g_assert_cmpint(alsa_get_output_time(), ==, 100);
	g_assert_cmpint(alsa_get_output_time(), ==, 100);
	g_assert_true(alsa_playing());
	g_assert_false(output_core_failed(core));
	g_assert_true(output_core_is_going(core));
	device.delay_errno = 0;
	g_assert_cmpint(alsa_get_output_time(), ==, 100);
	g_assert_true(alsa_playing());
	threshold_core_stop(&device);
}

#endif
