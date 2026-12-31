#include <glib.h>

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

snd_pcm_t *alsa_pcm;
snd_output_t *alsa_logs;
int alsa_hw_buffer_size, alsa_hw_period_size;
int alsa_hw_buffer_size_in, alsa_hw_period_size_in;
struct snd_format *alsa_inputf;
struct snd_format *alsa_effectf;
struct snd_format *alsa_outputf;
gboolean alsa_can_pause;
convert_func_t alsa_convert_func;
convert_channel_func_t alsa_stereo_convert_func;
convert_freq_func_t alsa_frequency_convert_func;

static guint8 written_audio[4096];
static int written_audio_len;
static snd_pcm_state_t resume_pcm_state;
static int resume_prepared_bytes;
static AlsaThresholdDevice *threshold_device;
static void (*threshold_before_start_hook)(void);

void xmms_usleep(gint usec)
{
	g_usleep(usec);
}

#include "alsa-threshold-tests.h"
#include "alsa-eof-tests.h"
#include "alsa-loss-tests.h"

snd_pcm_sframes_t snd_pcm_bytes_to_frames(snd_pcm_t *pcm, ssize_t bytes)
{
	(void) pcm;
	return bytes / 4;
}

ssize_t snd_pcm_frames_to_bytes(snd_pcm_t *pcm, snd_pcm_sframes_t frames)
{
	(void) pcm;
	return frames * 4;
}

snd_pcm_sframes_t snd_pcm_writei(snd_pcm_t *pcm, const void *buffer,
				 snd_pcm_uframes_t size)
{
	size_t bytes = (size_t) size * 4;

	(void) pcm;
	if (threshold_device)
	{
		int accepted = threshold_device_write(threshold_device, buffer,
						      bytes);
		if (accepted <= 0 &&
		    threshold_device->state != SND_PCM_STATE_PREPARED &&
		    threshold_device->state != SND_PCM_STATE_RUNNING)
			return -EBADFD;
		return accepted / threshold_device->frame_bytes;
	}
	g_assert_cmpuint(written_audio_len + bytes, <=,
			 sizeof(written_audio));
	memcpy(written_audio + written_audio_len, buffer, bytes);
	written_audio_len += bytes;
	return size;
}

int alsa_handle_error(int err)
{
	return err;
}

static guint8 resume_written[16384];
static int resume_written_len;
static int resume_device_bytes = -1;

static int resume_write_chunk(void *ctx, const char *buf, int len)
{
	(void) ctx;
	g_assert_cmpint(resume_written_len + len, <=,
			 (int) sizeof resume_written);
	memcpy(resume_written + resume_written_len, buf, len);
	resume_written_len += len;
	if (resume_pcm_state == SND_PCM_STATE_PREPARED)
	{
		resume_prepared_bytes += len;
		if (resume_prepared_bytes >= 128)
			resume_pcm_state = SND_PCM_STATE_RUNNING;
	}
	return len;
}

static int resume_device_buffer_used(void *ctx)
{
	(void) ctx;
	return resume_device_bytes >= 0 ? resume_device_bytes :
		resume_written_len;
}

static const OutputCoreOps resume_ops = {
	.write_chunk = resume_write_chunk,
	.device_buffer_used = resume_device_buffer_used,
	.pause_begin = alsa_pause_begin,
	.unpause = alsa_unpause,
};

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
	(void) pcm;
	*delay = threshold_device ? threshold_device_delay(threshold_device) : 0;
	return threshold_device ? threshold_device->delay_errno : 0;
}

int snd_pcm_poll_descriptors_count(snd_pcm_t *pcm)
{
	(void) pcm;
	return 0;
}

static void test_pending_resume_keeps_queued_audio(void)
{
	OutputCoreFormat fmt;
	char data[256];
	char pcm_storage;
	int guard = 0;

	memset(data, 0x5a, sizeof data);
	alsa_cfg_reset(G_MAXINT);
	alsa_can_pause = TRUE;
	alsa_pcm = (snd_pcm_t *) &pcm_storage;
	resume_pcm_state = SND_PCM_STATE_RUNNING;
	resume_written_len = 0;
	resume_device_bytes = -1;
	output_core_format_set(&fmt, 0, 44100, 2, 176400,
			       OUTPUT_SAMPLE_S16, TRUE);
	core = output_core_new(&resume_ops, NULL);
	output_core_set_formats(core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(core, 4096, 0, 0, 64, FALSE, FALSE));
	g_assert_true(output_core_write(core, data, sizeof data));
	g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(resume_written_len, ==, 64);
	alsa_pause(TRUE);
	g_assert_true(output_core_pump_once(core));
	/* Paused with queued audio holds the pipeline: not completion. */
	g_assert_true(alsa_playing());
	alsa_pause(FALSE);
	g_assert_true(alsa_playing());
	while (output_core_used(core) > 0 && guard++ < 100)
		output_core_pump_once(core);
	g_assert_cmpint(resume_written_len, ==, (int) sizeof data);
	g_assert_cmpint(memcmp(resume_written, data, sizeof data), ==, 0);
	output_core_stop(core);
	output_core_destroy(core);
	core = NULL;
	alsa_pcm = NULL;
	alsa_can_pause = FALSE;
	alsa_cfg_clear();
}

static void test_fallback_resume_keeps_queued_audio(void)
{
	OutputCoreFormat fmt;
	char data[256];
	char pcm_storage;
	int guard = 0;
	int resumed_pump = 0;

	memset(data, 0xa5, sizeof data);
	alsa_cfg_reset(G_MAXINT);
	alsa_can_pause = FALSE;
	alsa_pcm = (snd_pcm_t *) &pcm_storage;
	resume_pcm_state = SND_PCM_STATE_RUNNING;
	resume_prepared_bytes = 0;
	resume_written_len = 0;
	resume_device_bytes = -1;
	output_core_format_set(&fmt, 0, 44100, 2, 176400,
			       OUTPUT_SAMPLE_S16, TRUE);
	core = output_core_new(&resume_ops, NULL);
	output_core_set_formats(core, &fmt, &fmt, &fmt);
	g_assert_true(output_core_start(core, 4096, 0, 0, 64, FALSE, FALSE));
	g_assert_true(output_core_write(core, data, sizeof data));
	g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(resume_written_len, ==, 64);
	alsa_pause(TRUE);
	g_assert_true(output_core_pump_once(core));
	g_assert_cmpint(resume_pcm_state, ==, SND_PCM_STATE_PREPARED);
	/* Fallback pause discards the device buffer, not the queue: the
	   paused ring keeps the pipeline playing. */
	g_assert_true(alsa_playing());
	alsa_pause(FALSE);
	g_assert_true(alsa_playing());
	while (output_core_used(core) > 0 && guard++ < 100)
	{
		g_assert_true(output_core_pump_once(core));
		if (resumed_pump == 0)
			g_assert_cmpint(resume_pcm_state, ==,
					SND_PCM_STATE_PREPARED);
		g_assert_true(alsa_playing());
		resumed_pump++;
	}
	g_assert_cmpint(resume_pcm_state, ==, SND_PCM_STATE_RUNNING);
	g_assert_cmpint(resume_written_len, ==, (int) sizeof data);
	g_assert_cmpint(memcmp(resume_written, data, sizeof data), ==, 0);
	output_core_stop(core);
	output_core_destroy(core);
	core = NULL;
	alsa_pcm = NULL;
	alsa_can_pause = FALSE;
	alsa_cfg_clear();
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

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/alsa-volume/falls-back-without-mixer",
			test_falls_back_to_software_volume_without_a_mixer);
	g_test_add_func("/alsa-volume/soft-volume-at-device-write",
			test_soft_volume_applied_at_device_write);
	g_test_add_func("/alsa-volume/pending-resume-keeps-queued-audio",
			test_pending_resume_keeps_queued_audio);
	g_test_add_func("/alsa-volume/fallback-resume-keeps-queued-audio",
			test_fallback_resume_keeps_queued_audio);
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
	g_test_add_func("/alsa-volume/paused-drain-reports-playing",
			test_paused_drain_reports_playing);
	g_test_add_func("/alsa-volume/stale-fallback-holds-position",
			test_stale_fallback_holds_position);
	g_test_add_func("/alsa-volume/paused-tail-holds-position",
			test_paused_tail_holds_position);
	g_test_add_func("/alsa-volume/dropped-empty-ring-reports-failure",
			test_dropped_empty_ring_reports_failure);
	g_test_add_func("/alsa-volume/disconnected-final-drain-reports-failure",
			test_disconnected_final_drain_reports_failure);
	g_test_add_func("/alsa-volume/temporary-unavailable-still-freezes",
			test_temporary_unavailable_still_freezes);

	return g_test_run();
}
