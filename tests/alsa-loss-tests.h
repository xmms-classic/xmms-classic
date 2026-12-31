#ifndef ALSA_LOSS_TESTS_H
#define ALSA_LOSS_TESTS_H

#include "alsa-threshold-fixture.h"

/* Uses threshold_core_start() from alsa-threshold-tests.h. */

/* Dropped with an empty ring: the loss is undiscoverable, so fail. */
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

/* Disconnected mid-drain: the terminal report must reach failure. */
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

/* A transient delay error stays unknown: frozen position, no failure. */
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

/* A Running device with a terminally failed delay never becomes writable:
   the adapter must remember it so the failing write publishes. */
static void test_terminal_error_writes_fail_promptly(void)
{
	AlsaThresholdDevice device;
	char *data;
	int total = 0;
	int guard = 0;

	threshold_device_init(&device, 44100, 2);
	data = g_malloc(device.buffer_bytes + 2048);
	memset(data, 0x5a, device.buffer_bytes + 2048);
	threshold_core_start(&device);
	output_core_free(core);
	output_core_free(core);
	while (device.queued_bytes < device.buffer_bytes && guard++ < 200)
	{
		g_assert_true(output_core_write(core, data + total, 8820));
		total += 8820;
		output_core_pump_once(core);
	}
	g_assert_cmpint(device.queued_bytes, ==, device.buffer_bytes);
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_true(output_core_write(core, data + total, 2048));
	g_assert_cmpint(output_core_used(core), ==, 2048);

	device.delay_errno = -ENODEV;
	g_assert_true(output_core_is_going(core));
	g_assert_cmpint(alsa_get_output_time(), !=, -2);
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*alsa_write_chunk*write error*");
	guard = 0;
	while (output_core_is_going(core) && guard++ < 100)
		output_core_pump_once(core);
	g_test_assert_expected_messages();
	g_assert_true(output_core_failed(core));
	g_assert_cmpint(alsa_get_output_time(), ==, -2);
	g_assert_false(alsa_playing());
	threshold_core_stop(&device);
	g_free(data);
}

/* A one-shot terminal delay error that recovers without a reopen must
   resume polling and drain instead of a false failure. */
static void test_recovered_device_resumes_polling(void)
{
	AlsaThresholdDevice device;
	char *data;
	int total = 0;
	int guard = 0;

	threshold_device_init(&device, 44100, 2);
	data = g_malloc(device.buffer_bytes + 2048);
	memset(data, 0x5a, device.buffer_bytes + 2048);
	threshold_core_start(&device);
	output_core_free(core);
	output_core_free(core);
	while (device.queued_bytes < device.buffer_bytes && guard++ < 200)
	{
		g_assert_true(output_core_write(core, data + total, 8820));
		total += 8820;
		output_core_pump_once(core);
	}
	g_assert_cmpint(device.queued_bytes, ==, device.buffer_bytes);
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_true(output_core_write(core, data + total, 2048));
	g_assert_cmpint(output_core_used(core), ==, 2048);

	/* The follow-up measurement succeeds and must clear the latch. */
	device.delay_errno_once = -ENODEV;
	g_assert_cmpint(alsa_get_output_time(), !=, -2);
	g_assert_cmpint(alsa_get_output_time(), !=, -2);
	guard = 0;
	while (output_core_used(core) > 0 && guard++ < 50)
	{
		output_core_pump_once(core);
		g_assert_false(output_core_failed(core));
	}
	g_assert_true(output_core_is_going(core));
	g_assert_cmpint(output_core_used(core), ==, 2048);
	g_assert_cmpint(device.queued_bytes, ==, device.buffer_bytes);

	g_assert_true(threshold_device_play(&device, 17640));
	guard = 0;
	while (output_core_used(core) > 0 && guard++ < 100)
		output_core_pump_once(core);
	g_assert_cmpint(output_core_used(core), ==, 0);
	g_assert_false(output_core_failed(core));
	g_assert_true(output_core_is_going(core));
	g_assert_true(threshold_device_play_all(&device));
	g_assert_false(alsa_playing());
	g_assert_cmpint(alsa_get_output_time(), ==, alsa_get_written_time());
	g_assert_false(output_core_failed(core));
	threshold_core_stop(&device);
	g_free(data);
}

/* A mono S16 device whose successful delay measures -1 frame reports -2
   bytes: the value must stay unknown, never the terminal gone sentinel. */
static void test_negative_delay_stays_unknown(void)
{
	AlsaThresholdDevice device;
	char data[8820];
	int guard = 0;

	memset(data, 0x5a, sizeof data);
	threshold_device_init(&device, 44100, 1);
	threshold_core_start(&device);
	g_assert_true(output_core_write(core, data, sizeof data));
	output_core_free(core);
	output_core_free(core);
	while (output_core_used(core) > 0 && guard++ < 100)
		g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(device.starts, ==, 1);
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_cmpint(device.queued_bytes, ==, (int) sizeof data);

	device.delay_frames = -1;
	g_assert_true(alsa_playing());
	g_assert_cmpint(alsa_get_written_time(), ==, 50);
	g_assert_cmpint(alsa_get_output_time(), >=, 0);
	g_assert_cmpint(alsa_get_output_time(), !=, -2);
	g_assert_true(output_core_is_going(core));
	g_assert_false(output_core_failed(core));
	threshold_core_stop(&device);
}

#endif
