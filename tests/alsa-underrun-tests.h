#ifndef ALSA_UNDERRUN_TESTS_H
#define ALSA_UNDERRUN_TESTS_H

#include "alsa-threshold-fixture.h"

/* A volume change can underrun the endpoint mid-stream: the write must
 * recover through EPIPE and resume with the input replayed byte-exact. */
#define UNDERRUN_STEPS 5

static int underrun_produce(AlsaThresholdDevice *device, char *data,
			    int *total, int cap)
{
	int wrote = 0;

	while (output_core_ring_used(core) < device->period_bytes &&
	       *total < cap) {
		g_assert_true(output_core_write(core, data + *total,
						device->period_bytes));
		*total += device->period_bytes;
		wrote++;
	}
	return wrote;
}

static void underrun_scenario(gboolean poll_err_in_xrun)
{
	AlsaThresholdDevice device;
	char *data;
	int cap, total = 0, guard = 0, step;

	threshold_device_init(&device, 44100, 2);
	device.poll_err_in_xrun = poll_err_in_xrun;
	cap = (UNDERRUN_STEPS + 2) * (device.buffer_bytes +
				      device.period_bytes);
	data = g_malloc(cap);
	for (int i = 0; i < cap; i++)
		data[i] = (char)(i % 127);
	threshold_core_start(&device);

	g_assert_true(output_core_write(core, data, device.buffer_bytes));
	total = device.buffer_bytes;
	output_core_free(core);
	output_core_free(core);
	guard = 0;
	while (device.queued_bytes < device.buffer_bytes && guard++ < 200) {
		underrun_produce(&device, data, &total, cap);
		output_core_pump_once(core);
	}
	g_assert_cmpint(device.queued_bytes, ==, device.buffer_bytes);
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_cmpint(device.starts, ==, 1);

	for (step = 0; step < UNDERRUN_STEPS; step++) {
		g_assert_true(threshold_device_play(&device,
						    device.period_bytes));
		/* Each key press consumes the queued audio and underruns. */
		g_assert_true(threshold_device_play_all(&device));
		g_assert_cmpint(device.state, ==, SND_PCM_STATE_XRUN);
		g_assert_false(output_core_failed(core));
		guard = 0;
		while ((device.state != SND_PCM_STATE_RUNNING ||
			device.queued_bytes < device.buffer_bytes) &&
		       guard++ < 300) {
			underrun_produce(&device, data, &total, cap);
			output_core_pump_once(core);
		}
		g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
		g_assert_cmpint(device.queued_bytes, ==, device.buffer_bytes);
		g_assert_cmpint(device.starts, ==, step + 2);
		g_assert_false(output_core_failed(core));
		g_assert_cmpint(alsa_get_output_time(), !=, -2);
	}

	guard = 0;
	while ((output_core_ring_used(core) > 0 || device.queued_bytes > 0) &&
	       guard++ < 400) {
		underrun_produce(&device, data, &total, cap);
		output_core_pump_once(core);
		while (device.queued_bytes > device.period_bytes)
			g_assert_true(threshold_device_play(&device,
							    device.period_bytes));
	}
	g_assert_cmpint(output_core_ring_used(core), ==, 0);
	if (device.queued_bytes > 0)
		g_assert_true(threshold_device_play_all(&device));
	g_assert_cmpint(total, ==, cap);
	g_assert_cmpint(device.played->len, ==, cap);
	g_assert_cmpmem(device.played->data, cap, data, cap);
	g_assert_cmpint(device.starts, ==, UNDERRUN_STEPS + 1);
	g_assert_false(output_core_failed(core));
	g_assert_false(alsa_playing());
	threshold_core_stop(&device);
	g_free(data);
}

static void test_volume_step_underrun_recovers_without_loss(void)
{
	underrun_scenario(FALSE);
}

/* Hardware endpoints report POLLERR on an underrun without POLLOUT, so
 * polling alone never unblocks the stream; the write must recheck. */
static void test_underrun_poll_error_still_recovers(void)
{
	underrun_scenario(TRUE);
}

#endif
