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

#endif
