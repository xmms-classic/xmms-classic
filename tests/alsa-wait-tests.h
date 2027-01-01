#ifndef ALSA_WAIT_TESTS_H
#define ALSA_WAIT_TESTS_H

static void test_poll_storage_reused_and_event_wait(void)
{
	AlsaThresholdDevice device;
	char data[64] = { 0 };
	struct pollfd *storage;
	int capacity;

	threshold_device_init(&device, 44100, 2);
	threshold_core_start(&device);
	output_core_set_prebuffer(core, FALSE);
	device.state = SND_PCM_STATE_RUNNING;
	poll_calls = 0;

	g_assert_true(output_core_write(core, data, sizeof data));
	g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(poll_calls, >=, 1);
	g_assert_cmpint(poll_last_timeout, ==, -1);
	g_assert_cmpuint(poll_last_nfds, ==, 2);
	g_assert_cmpint(alsa_poll_fds[1].fd, ==, output_core_wake_fd(core));
	storage = alsa_poll_fds;
	capacity = alsa_poll_capacity;
	g_assert_nonnull(storage);

	g_assert_true(output_core_write(core, data, sizeof data));
	g_assert_true(output_core_pump_once(core));
	g_assert_true(alsa_poll_fds == storage);
	g_assert_cmpint(alsa_poll_capacity, ==, capacity);
	threshold_core_stop(&device);
}

static void test_poll_wakes_on_control_event(void)
{
	AlsaThresholdDevice device;

	threshold_device_init(&device, 44100, 2);
	threshold_core_start(&device);
	device.state = SND_PCM_STATE_RUNNING;
	device.queued_bytes = device.buffer_bytes;
	output_core_wake(core);
	{
		gboolean ready = alsa_wait_writable(NULL, -1);

		g_assert_false(ready);
	}
	g_assert_cmpint(poll_last_timeout, ==, -1);
	threshold_core_stop(&device);
}

static void test_poll_aggregate_revents_initialized(void)
{
	AlsaThresholdDevice device;

	threshold_device_init(&device, 44100, 2);
	threshold_core_start(&device);
	device.state = SND_PCM_STATE_RUNNING;
	device.queued_bytes = device.buffer_bytes;
	poll_fd_count = 2;
	alsa_poll_reserve_locked(3);
	alsa_poll_revents[0] = POLLOUT;
	alsa_poll_revents[1] = POLLOUT;
	alsa_poll_revents[2] = POLLOUT;
	output_core_wake(core);
	{
		gboolean ready = alsa_wait_writable(NULL, -1);

		g_assert_false(ready);
	}
	poll_fd_count = 1;
	threshold_core_stop(&device);
}

static void test_control_wake_wins_over_device_readiness(void)
{
	AlsaThresholdDevice device;
	gboolean ready;

	threshold_device_init(&device, 44100, 2);
	threshold_core_start(&device);
	device.state = SND_PCM_STATE_RUNNING;
	output_core_wake(core);
	ready = alsa_wait_writable(NULL, -1);
	g_assert_false(ready);
	poll_revents_error_once = TRUE;
	ready = alsa_wait_writable(NULL, -1);
	g_assert_false(ready);
	poll_revents_error_once = FALSE;
	threshold_core_stop(&device);
}

static void test_poll_error_rechecks_write(void)
{
	AlsaThresholdDevice device;

	threshold_device_init(&device, 44100, 2);
	threshold_core_start(&device);
	device.state = SND_PCM_STATE_RUNNING;
	device.queued_bytes = device.buffer_bytes;
	poll_error_once = 1;
	{
		gboolean ready = alsa_wait_writable(NULL, -1);

		g_assert_true(ready);
	}
	g_assert_cmpint(poll_error_once, ==, 0);
	threshold_core_stop(&device);
}

static void test_spurious_poll_rechecks_write(void)
{
	AlsaThresholdDevice device;

	threshold_device_init(&device, 44100, 2);
	threshold_core_start(&device);
	device.state = SND_PCM_STATE_RUNNING;
	device.queued_bytes = device.buffer_bytes;
	poll_spurious = TRUE;
	{
		gboolean ready = alsa_wait_writable(NULL, -1);

		g_assert_true(ready);
	}
	threshold_core_stop(&device);
}

static void test_wait_without_wake_descriptor_is_bounded(void)
{
	AlsaThresholdDevice device;

	threshold_device_init(&device, 44100, 2);
	threshold_core_start(&device);
	device.state = SND_PCM_STATE_RUNNING;
	device.queued_bytes = device.buffer_bytes;
	output_core_wake_close(core);
	poll_last_timeout = -99;
	{
		gboolean ready = alsa_wait_writable(NULL, -1);

		g_assert_false(ready);
	}
	g_assert_cmpint(poll_last_timeout, ==, 10);
	threshold_core_stop(&device);
}

#endif
