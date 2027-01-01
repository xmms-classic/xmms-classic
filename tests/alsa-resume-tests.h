#ifndef ALSA_RESUME_TESTS_H
#define ALSA_RESUME_TESTS_H

#include <string.h>

/* Resume fixtures shared by the pause tests in alsa-playing-tests.h:
   the fake device starts RUNNING, flips to RUNNING after 128 prepared
   bytes and answers the written length as its delay estimate. */
static snd_pcm_state_t resume_pcm_state;
static int resume_prepared_bytes;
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

#endif
