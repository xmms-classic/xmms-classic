#include <glib.h>
#include <sys/syscall.h>
#include <unistd.h>

#include "test-alsa-fixture.h"
#include "alsa-threshold-fixture.h"
static void (*alsa_after_snapshot_hook)(void);
#define ALSA_AFTER_SNAPSHOT() \
	do { \
		if (alsa_after_snapshot_hook) \
			alsa_after_snapshot_hook(); \
	} while (0)

#include "../Output/alsa/audio.c"
#include "../Output/core/output_core_internal.h"

static guint8 written_audio[4096];
static int written_audio_len;
static AlsaThresholdDevice *threshold_device;
static void (*threshold_before_start_hook)(void);

void xmms_usleep(gint usec)
{
	g_usleep(usec);
}

#include "alsa-threshold-tests.h"
#include "alsa-final-transfer-tests.h"
#include "alsa-eof-tests.h"
#include "alsa-loss-tests.h"
#include "alsa-recovery-tests.h"
#include "alsa-underrun-tests.h"

snd_pcm_sframes_t snd_pcm_bytes_to_frames(snd_pcm_t *pcm, ssize_t bytes)
{
	(void) pcm;
	return bytes / (threshold_device ? threshold_device->frame_bytes : 4);
}

ssize_t snd_pcm_frames_to_bytes(snd_pcm_t *pcm, snd_pcm_sframes_t frames)
{
	(void) pcm;
	return frames * (threshold_device ? threshold_device->frame_bytes : 4);
}

snd_pcm_sframes_t snd_pcm_writei(snd_pcm_t *pcm, const void *buffer,
				 snd_pcm_uframes_t size)
{
	size_t bytes = (size_t) size * (threshold_device ?
					threshold_device->frame_bytes : 4);

	(void) pcm;
	if (threshold_device)
	{
		int accepted = threshold_device_write(threshold_device, buffer,
						      bytes);
		if (accepted <= 0)
		{
			/* A blocking device with no room cannot accept now;
			   an underrun device reports EPIPE and a wrong-state
			   device reports EBADFD. */
			if (threshold_device->state == SND_PCM_STATE_PREPARED ||
			    threshold_device->state == SND_PCM_STATE_RUNNING)
				return -EAGAIN;
			if (threshold_device->state == SND_PCM_STATE_XRUN)
				return -EPIPE;
			return -EBADFD;
		}
		return accepted / threshold_device->frame_bytes;
	}
	g_assert_cmpuint(written_audio_len + bytes, <=,
			 sizeof(written_audio));
	memcpy(written_audio + written_audio_len, buffer, bytes);
	written_audio_len += bytes;
	return size;
}

int snd_pcm_close(snd_pcm_t *pcm)
{
	(void)pcm;
	return 0;
}

#include "alsa-resume-tests.h"

#include "alsa-playing-tests.h"

snd_pcm_state_t snd_pcm_state(snd_pcm_t *pcm)
{
	(void) pcm;
	if (threshold_device)
		return threshold_device->state;
	return resume_pcm_state;
}

int snd_pcm_pause(snd_pcm_t *pcm, int enable)
{
	(void) pcm;
	if (threshold_device)
		return threshold_device_pause(threshold_device, enable);
	resume_pcm_state = enable ? SND_PCM_STATE_PAUSED :
		SND_PCM_STATE_RUNNING;
	return 0;
}

int snd_pcm_drop(snd_pcm_t *pcm)
{
	(void) pcm;
	if (threshold_device)
	{
		threshold_device_drop(threshold_device);
		return 0;
	}
	resume_pcm_state = SND_PCM_STATE_SETUP;
	resume_prepared_bytes = 0;
	return 0;
}

int snd_pcm_prepare(snd_pcm_t *pcm)
{
	(void) pcm;
	if (threshold_device)
	{
		threshold_device_prepare(threshold_device);
		return 0;
	}
	resume_pcm_state = SND_PCM_STATE_PREPARED;
	resume_prepared_bytes = 0;
	return 0;
}

int snd_pcm_start(snd_pcm_t *pcm)
{
	(void) pcm;
	if (threshold_device)
	{
		if (threshold_before_start_hook)
			threshold_before_start_hook();
		return threshold_device_start(threshold_device);
	}
	if (resume_pcm_state == SND_PCM_STATE_PREPARED)
		resume_pcm_state = SND_PCM_STATE_RUNNING;
	return 0;
}

int snd_pcm_delay(snd_pcm_t *pcm, snd_pcm_sframes_t *delay)
{
	int err;

	(void) pcm;
	*delay = threshold_device ? threshold_device_delay(threshold_device) : 0;
	if (!threshold_device)
		return 0;
	err = threshold_device->delay_errno;
	if (threshold_device->delay_errno_once)
	{
		err = threshold_device->delay_errno_once;
		threshold_device->delay_errno_once = 0;
	}
	return err;
}

static gboolean threshold_poll_writable(void)
{
	return threshold_device &&
		(threshold_device->always_writable ||
		 threshold_device->queued_bytes < threshold_device->buffer_bytes);
}

static gboolean threshold_poll_events(unsigned short *revents)
{
	if (threshold_device && threshold_device->poll_err_in_xrun &&
	    threshold_device->state == SND_PCM_STATE_XRUN) {
		*revents = POLLERR;
		return TRUE;
	}
	*revents = threshold_poll_writable() ? POLLOUT : 0;
	return threshold_poll_writable();
}

static int poll_fd_count = 1, poll_error_once;
static gboolean poll_spurious, poll_revents_error_once;

int snd_pcm_poll_descriptors(snd_pcm_t *pcm, struct pollfd *pfds,
			     unsigned int nfds)
{
	unsigned int i;
	(void) pcm;
	for (i = 0; i < nfds && i < (unsigned int) poll_fd_count; i++)
		pfds[i] = (struct pollfd) { .fd = i == 0 ? 1 : -1,
					    .events = POLLOUT };
	return poll_fd_count;
}

int snd_pcm_poll_descriptors_revents(snd_pcm_t *pcm, struct pollfd *pfds,
				     unsigned int nfds,
				     unsigned short *revents)
{
	(void) pcm;
	(void) pfds;
	(void) nfds;
	if (poll_revents_error_once) { poll_revents_error_once = FALSE; return -1; }
	threshold_poll_events(revents);
	return 0;
}

/* A blocking device reports POLLOUT only while it has queue room; a
 * hardware device signals an underrun with POLLERR instead. */
static int poll_calls;
static int poll_last_timeout;
static nfds_t poll_last_nfds;

int poll(struct pollfd *fds, nfds_t nfds, int timeout)
{
	unsigned short revents = 0;
	nfds_t i;

	poll_calls++;
	poll_last_timeout = timeout;
	poll_last_nfds = nfds;
	if (nfds == 0 || fds[0].fd != 1)
		return (int) syscall(SYS_poll, fds, nfds, timeout);
	if (poll_error_once) { poll_error_once = 0; errno = EIO; return -1; }
	for (i = 0; i < nfds; i++)
		fds[i].revents = 0;
	if (poll_spurious) { poll_spurious = FALSE; return 1; }
	int ready = 0;
	if (threshold_poll_events(&revents)) {
		fds[0].revents = (short)revents;
		ready++;
	}
	for (i = 1; i < nfds; i++)
	{
		struct pollfd wake = {
			.fd = fds[i].fd,
			.events = fds[i].events,
		};
		if (syscall(SYS_poll, &wake, 1, 0) > 0)
		{
			fds[i].revents = wake.revents;
			ready++;
		}
	}
	return ready;
}

int snd_pcm_poll_descriptors_count(snd_pcm_t *pcm)
{
	(void) pcm;
	return threshold_device ? poll_fd_count : 0;
}

static void test_falls_back_to_software_volume_without_a_mixer(void)
{
	alsa_cfg_reset(G_MAXINT);

	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*Attaching to mixer*failed*");
	assert_software_volume_roundtrip();
	g_test_assert_expected_messages();

	alsa_cfg_clear();
}

static void test_soft_volume_applied_at_device_write(void)
{
	struct snd_format fmt = {
		.rate = 44100,
		.channels = 2,
		.format = SND_PCM_FORMAT_S16_LE,
		.xmms_format = FMT_S16_LE,
		.sample_bits = 16,
		.bps = 176400,
	};
	gint16 samples[8];
	gint16 *out = (gint16 *) written_audio;
	char pcm_storage;
	int i;

	alsa_cfg_reset(G_MAXINT);
	alsa_cfg.soft_volume = TRUE;
	alsa_cfg.vol.left = 100;
	alsa_cfg.vol.right = 100;
	alsa_outputf = &fmt;
	alsa_pcm = (snd_pcm_t *) &pcm_storage;

	for (i = 0; i < 8; i++)
		samples[i] = 1000;

	written_audio_len = 0;
	g_assert_true(alsa_write_chunk(NULL, (char *) samples,
				       sizeof(samples)) == sizeof(samples));
	g_assert_cmpint(out[0], ==, 1000);
	g_assert_cmpint(out[1], ==, 1000);

	alsa_cfg.vol.left = 50;
	alsa_cfg.vol.right = 50;
	written_audio_len = 0;
	g_assert_true(alsa_write_chunk(NULL, (char *) samples,
				       sizeof(samples)) == sizeof(samples));
	g_assert_cmpint(out[0], <, 1000);
	g_assert_cmpint(out[0], >, 0);
	g_assert_cmpint(out[1], ==, out[0]);

	alsa_outputf = NULL;
	alsa_pcm = NULL;
	alsa_cfg_clear();
}

static void threshold_fail_mid_query(void)
{
	threshold_before_device_delay = NULL;
	threshold_device_drop(threshold_device);
	output_core_fail(core);
}

static void test_failure_spanning_query_reports_failure(void)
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
	g_assert_cmpint(device.starts, ==, 1);
	g_assert_true(threshold_device_play(&device, 17640));
	g_assert_cmpint(alsa_get_output_time(), ==, 100);

	threshold_before_device_delay = threshold_fail_mid_query;
	g_assert_cmpint(alsa_get_output_time(), ==, -2);
	threshold_before_device_delay = NULL;
	g_assert_cmpint(alsa_get_output_time(), ==, -2);
	g_assert_true(output_core_failed(core));
	g_assert_false(output_core_is_going(core));
	threshold_core_stop(&device);
}

static void test_paused_output_time_freezes(void)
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
	g_assert_cmpint(alsa_get_output_time(), ==, 100);

	alsa_pause(FALSE);
	g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(device.state, ==, SND_PCM_STATE_RUNNING);
	g_assert_cmpint(alsa_get_output_time(), ==, 100);
	g_assert_true(threshold_device_play_all(&device));
	g_assert_cmpint(alsa_get_output_time(), ==, 250);

	threshold_core_stop(&device);
}

static void test_dropped_device_holds_position(void)
{
	AlsaThresholdDevice device;
	char data[97020];
	int guard = 0;

	memset(data, 0x5a, sizeof data);
	threshold_device_init(&device, 44100, 2);
	threshold_core_start(&device);
	g_assert_true(output_core_write(core, data, sizeof data));
	output_core_free(core);
	output_core_free(core);
	while (output_core_used(core) > 8820 && guard++ < 100)
		g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(device.queued_bytes, ==, 88200);
	g_assert_cmpint(device.starts, ==, 1);
	g_assert_true(threshold_device_play(&device, 17640));
	g_assert_cmpint(alsa_get_output_time(), ==, 100);

	threshold_device_drop(&device);
	/* A dropped device holds or loses queued audio without playing it,
	   so it must not report completion to the player. */
	g_assert_true(alsa_playing());
	g_assert_cmpint(alsa_get_output_time(), ==, 100);
	g_assert_cmpint(alsa_get_output_time(), ==, 100);
	g_assert_cmpint(alsa_get_written_time(), ==, 550);
	g_assert_cmpint(alsa_get_output_time() + 1, <,
			alsa_get_written_time());

	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*alsa_write_chunk*write error*");
	while (output_core_used(core) > 0 && guard++ < 200)
		output_core_pump_once(core);
	g_test_assert_expected_messages();
	g_assert_true(output_core_failed(core));
	g_assert_cmpint(alsa_get_output_time(), ==, -2);
	g_assert_false(alsa_playing());
	threshold_core_stop(&device);
}

#include "alsa-wait-tests.h"

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/alsa-volume/poll-storage-reused-event-wait", test_poll_storage_reused_and_event_wait);
	g_test_add_func("/alsa-volume/poll-wakes-on-control-event", test_poll_wakes_on_control_event);
	g_test_add_func("/alsa-volume/control-wake-wins-over-device-readiness", test_control_wake_wins_over_device_readiness);
	g_test_add_func("/alsa-volume/poll-aggregate-revents-initialized", test_poll_aggregate_revents_initialized);
	g_test_add_func("/alsa-volume/poll-error-rechecks-write", test_poll_error_rechecks_write);
	g_test_add_func("/alsa-volume/spurious-poll-rechecks-write", test_spurious_poll_rechecks_write);
	g_test_add_func("/alsa-volume/wait-without-wake-descriptor-bounded", test_wait_without_wake_descriptor_is_bounded);
	g_test_add_func("/alsa-volume/falls-back-without-mixer", test_falls_back_to_software_volume_without_a_mixer);
	g_test_add_func("/alsa-volume/soft-volume-at-device-write", test_soft_volume_applied_at_device_write);
	g_test_add_func("/alsa-volume/pending-resume-keeps-queued-audio", test_pending_resume_keeps_queued_audio);
	g_test_add_func("/alsa-volume/fallback-resume-keeps-queued-audio", test_fallback_resume_keeps_queued_audio);
	g_test_add_func("/alsa-volume/threshold-short-track-eof",
			test_threshold_short_track_eof);
	g_test_add_func("/alsa-volume/threshold-final-transfer-playing",
			test_threshold_final_transfer_playing);
	g_test_add_func("/alsa-volume/threshold-final-transfer-output-time",
			test_threshold_final_transfer_output_time);
	g_test_add_func("/alsa-volume/threshold-start-failure",
			test_threshold_start_failure);
	g_test_add_func("/alsa-volume/threshold-transfer-mid-query-time",
			test_threshold_transfer_mid_query_time);
	g_test_add_func("/alsa-volume/fail-publication-reports-failure",
			test_fail_publication_reports_failure);
	g_test_add_func("/alsa-volume/threshold-concurrent-flush-failure",
			test_threshold_concurrent_flush_failure);
	g_test_add_func("/alsa-volume/threshold-transition",
			test_threshold_transition);
	g_test_add_func("/alsa-volume/pending-resume-snapshot-race",
			test_pending_resume_snapshot_race);
	g_test_add_func("/alsa-volume/threaded-playing-pause-snapshot",
			test_threaded_playing_pause_snapshot);
	g_test_add_func("/alsa-volume/failure-spanning-query-reports-failure",
			test_failure_spanning_query_reports_failure);
	g_test_add_func("/alsa-volume/paused-output-time-freezes",
			test_paused_output_time_freezes);
	g_test_add_func("/alsa-volume/dropped-device-holds-position",
			test_dropped_device_holds_position);
	g_test_add_func("/alsa-volume/short-tail-holds-position",
			test_short_tail_holds_position);
	g_test_add_func("/alsa-volume/stale-running-delay-drains-on-avail-update", test_stale_running_delay_drains_on_avail_update);
	g_test_add_func("/alsa-volume/paused-drain-reports-playing",
			test_paused_drain_reports_playing);
	g_test_add_func("/alsa-volume/stale-fallback-holds-position",
			test_stale_fallback_holds_position);
	g_test_add_func("/alsa-volume/stale-gone-unknown-recheck",
			test_stale_gone_unknown_recheck);
	g_test_add_func("/alsa-volume/busy-recheck-progress",
			test_busy_recheck_progress);
	g_test_add_func("/alsa-volume/busy-pause-recovery",
			test_busy_pause_recovery);
	g_test_add_func("/alsa-volume/stale-gone-write-reports-busy",
			test_stale_gone_write_reports_busy);
	g_test_add_func("/alsa-volume/stale-gone-write-reports-busy-ebadfd",
			test_stale_gone_write_reports_busy_ebadfd);
	g_test_add_func("/alsa-volume/paused-tail-holds-position",
			test_paused_tail_holds_position);
	g_test_add_func("/alsa-volume/dropped-empty-ring-reports-failure",
			test_dropped_empty_ring_reports_failure);
	g_test_add_func("/alsa-volume/disconnected-final-drain-reports-failure",
			test_disconnected_final_drain_reports_failure);
	g_test_add_func("/alsa-volume/drain-start-clears-gone-latch",
			test_drain_start_clears_gone_latch);
	g_test_add_func("/alsa-volume/temporary-unavailable-still-freezes",
			test_temporary_unavailable_still_freezes);
	g_test_add_func("/alsa-volume/terminal-error-writes-fail-promptly",
			test_terminal_error_writes_fail_promptly);
	g_test_add_func("/alsa-volume/recovered-device-resumes-polling",
			test_recovered_device_resumes_polling);
	g_test_add_func("/alsa-volume/negative-delay-stays-unknown",
			test_negative_delay_stays_unknown);
	g_test_add_func("/alsa-volume/threshold-transient-delay-start",
			test_threshold_transient_delay_start);
	g_test_add_func("/alsa-volume/volume-step-underrun-recovers-without-loss",
			test_volume_step_underrun_recovers_without_loss);
	g_test_add_func("/alsa-volume/underrun-poll-error-still-recovers",
			test_underrun_poll_error_still_recovers);

	return g_test_run();
}
