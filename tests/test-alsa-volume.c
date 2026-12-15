#include <glib.h>

#include "test-alsa-fixture.h"

#include "../Output/alsa/audio.c"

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

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/alsa-volume/falls-back-without-mixer",
			test_falls_back_to_software_volume_without_a_mixer);
	g_test_add_func("/alsa-volume/soft-volume-at-device-write",
			test_soft_volume_applied_at_device_write);

	return g_test_run();
}
