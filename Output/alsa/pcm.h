#ifndef ALSA_PCM_H
#define ALSA_PCM_H

#include "alsa.h"
#include "output_core.h"
#include <libxmms/xconvert.h>

struct snd_format
{
	unsigned int rate;
	unsigned int channels;
	snd_pcm_format_t format;
	AFormat xmms_format;
	int sample_bits;
	int bps;
};

extern snd_pcm_t *alsa_pcm;
extern snd_output_t *alsa_logs;
extern int alsa_hw_buffer_size, alsa_hw_period_size;
extern int alsa_hw_buffer_size_in, alsa_hw_period_size_in;
extern struct snd_format *alsa_inputf;
extern struct snd_format *alsa_effectf;
extern struct snd_format *alsa_outputf;
extern gboolean alsa_can_pause;
extern convert_func_t alsa_convert_func;
extern convert_channel_func_t alsa_stereo_convert_func;
extern convert_freq_func_t alsa_frequency_convert_func;

struct snd_format *snd_format_from_xmms(AFormat fmt, int rate,
					int channels);
static inline OutputSampleKind alsa_sample_kind(snd_pcm_format_t format)
{
	if (format == SND_PCM_FORMAT_U8)
		return OUTPUT_SAMPLE_U8;
	if (format == SND_PCM_FORMAT_S8)
		return OUTPUT_SAMPLE_S8;
	if (format == SND_PCM_FORMAT_U16_LE || format == SND_PCM_FORMAT_U16_BE ||
	    format == SND_PCM_FORMAT_U16)
		return OUTPUT_SAMPLE_U16;
	return OUTPUT_SAMPLE_S16;
}
static inline gboolean alsa_native_endian(snd_pcm_format_t format)
{
	if (format == SND_PCM_FORMAT_S16_LE || format == SND_PCM_FORMAT_U16_LE)
		return !IS_BIG_ENDIAN;
	if (format == SND_PCM_FORMAT_S16_BE || format == SND_PCM_FORMAT_U16_BE)
		return IS_BIG_ENDIAN;
	return TRUE;
}
int alsa_setup(struct snd_format *f);
void alsa_close_pcm(void);
int alsa_handle_error(int err);
snd_pcm_sframes_t alsa_get_avail(void);
void alsa_formats_free(void);

#endif
