#ifndef ALSA_RECOVERY_TESTS_H
#define ALSA_RECOVERY_TESTS_H

#include "alsa-threshold-fixture.h"

/* One terminal measurement latches the gone memory while the device
   stays healthy and full, so the readiness bypass forces a write into
   the full buffer: the write must recheck and report busy. */
static void full_device_scenario(int once_errno, gboolean unknown)
{
	AlsaThresholdDevice device;
	char *data;
	int tail = once_errno ? 2048 : 176;
	int total = 0;
	int guard = 0;

	threshold_device_init(&device, 44100, 2);
	data = g_malloc(device.buffer_bytes + tail);
	memset(data, 0x5a, device.buffer_bytes + tail);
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
	g_assert_true(output_core_write(core, data + total, tail));
	g_assert_cmpint(output_core_used(core), ==, tail);

	if (!once_errno)
	{
		device.always_writable = TRUE;
		device.delay_errno_once = -EAGAIN;
		output_core_pump_once(core);
		g_assert_cmpint(device.delay_errno_once, ==, 0);
		device.delay_frames = -1;
		for (int i = 0; i < 300; i++)
			output_core_pump_once(core);
		device.delay_frames = 0;
		alsa_pause(TRUE);
		output_core_pump_once(core);
		device.state = SND_PCM_STATE_RUNNING;
		for (int i = 0; i < 1000; i++)
			output_core_pump_once(core);
		g_assert_true(output_core_is_paused(core));
		g_assert_false(output_core_failed(core));
		alsa_pause(FALSE);
		for (int i = 0; i < 300; i++)
			output_core_pump_once(core);
		g_assert_cmpint(output_core_used(core), ==, tail);
	}
	device.delay_errno = once_errno;
	g_assert_cmpint(alsa_get_output_time(), !=, -2);
	device.delay_errno = 0;
	if (unknown)
	{
		device.delay_errno_once = -EAGAIN;
		g_assert_false(output_core_pump_once(core));
		g_assert_false(output_core_failed(core));
		g_assert_cmpint(output_core_used(core), ==, tail);
		g_assert_false(alsa_gone);
		device.delay_errno = once_errno;
		g_assert_true(alsa_playing());
		device.delay_errno = 0;
		device.delay_frames = -1;
		g_assert_false(output_core_pump_once(core));
		g_assert_false(output_core_failed(core));
		g_assert_true(alsa_gone);
		device.delay_frames = 0;
	}
	guard = 0;
	while (output_core_used(core) > 0 && guard++ < 100)
	{
		output_core_pump_once(core);
		g_assert_false(output_core_failed(core));
		g_assert_false(alsa_gone);
		threshold_device_play(&device, 8820);
	}
	g_assert_cmpint(output_core_used(core), ==, 0);
	g_assert_true(output_core_is_going(core));
	g_assert_false(output_core_failed(core));
	g_assert_cmpint(alsa_get_output_time(), !=, -2);
	g_assert_true(threshold_device_play_all(&device));
	g_assert_cmpmem(device.played->data, device.played->len, data, total + tail);
	threshold_core_stop(&device);
	g_free(data);
}

static void unavailable_pump_delay(void)
{
	threshold_device->delay_errno_once = -EAGAIN;
}

static void test_busy_recheck_progress(void)
{
	AlsaThresholdDevice device;
	char data[44100 + 2048];

	for (gsize i = 0; i < sizeof data; i++)
		data[i] = (char) (i % 127);
	threshold_device_init(&device, 44100, 2);
	threshold_core_start_ops(&device, &threshold_race_ops);
	output_core_free(core);
	output_core_free(core);
	g_assert_true(output_core_write(core, data, 44100));
	for (int i = 0; i < 5; i++)
		g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_true(output_core_write(core, data + 44100, 2048));
	device.block_writes = TRUE;
	threshold_before_device_delay = unavailable_pump_delay;
	for (int i = 0; i < 499; i++)
		g_assert_false(output_core_pump_once(core));
	g_assert_true(threshold_device_play(&device, 9600));
	g_assert_false(output_core_pump_once(core));
	g_assert_false(output_core_failed(core));
	g_assert_cmpint(output_core_used(core), ==, 2048);
	g_assert_cmpint(alsa_get_output_time(), ==, 0);
	threshold_before_device_delay = NULL;
	device.block_writes = FALSE;
	g_assert_true(output_core_pump_once(core));
	g_assert_true(threshold_device_play_all(&device));
	g_assert_false(alsa_playing());
	g_assert_cmpmem(device.played->data, device.played->len, data, sizeof data);
	threshold_core_stop(&device);
}

static void test_stale_gone_unknown_recheck(void)
{
	full_device_scenario(-ENODEV, TRUE);
	full_device_scenario(-EBADFD, TRUE);
}

static void test_busy_pause_recovery(void)
{
	full_device_scenario(0, FALSE);
}

static void test_stale_gone_write_reports_busy(void)
{
	full_device_scenario(-ENODEV, FALSE);
}

static void test_stale_gone_write_reports_busy_ebadfd(void)
{
	full_device_scenario(-EBADFD, FALSE);
}

/* A usable start-decision measurement must clear the latch. */
static void test_drain_start_clears_gone_latch(void)
{
	AlsaThresholdDevice device;
	char *data;
	int total = 0;
	int guard = 0;

	threshold_device_init(&device, 44100, 2);
	data = g_malloc(device.buffer_bytes + 2048);
	memset(data, 0x5a, device.buffer_bytes + 2048);
	threshold_core_start(&device);
	g_assert_true(output_core_write(core, data, 8820));
	output_core_free(core);
	output_core_free(core);

	device.delay_errno = -ENODEV;
	g_assert_cmpint(alsa_get_output_time(), !=, -2);
	/* The query latches; the disarmed device is healthy at write time. */
	device.delay_errno = 0;

	guard = 0;
	while (output_core_used(core) > 0 && guard++ < 100)
	{
		output_core_pump_once(core);
		g_assert_false(output_core_failed(core));
	}
	g_assert_cmpint(device.starts, ==, 1);
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_false(alsa_gone);

	while (device.queued_bytes < device.buffer_bytes && guard++ < 200)
	{
		g_assert_true(output_core_write(core, data + total, 8820));
		total += 8820;
		output_core_pump_once(core);
	}
	g_assert_true(output_core_write(core, data + total, 2048));
	g_assert_cmpint(output_core_used(core), ==, 2048);
	guard = 0;
	while (output_core_used(core) > 0 && guard++ < 100)
	{
		output_core_pump_once(core);
		g_assert_false(output_core_failed(core));
		threshold_device_play(&device, 8820);
	}
	g_assert_cmpint(output_core_used(core), ==, 0);
	g_assert_true(output_core_is_going(core));
	g_assert_false(output_core_failed(core));
	threshold_core_stop(&device);
	g_free(data);
}

#endif
