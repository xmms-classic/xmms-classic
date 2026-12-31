/*  XMMS - ALSA output plugin
 *  Copyright (C) 2001-2003 Matthieu Sozeau <mattam@altern.org>
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2006  Haavard Kvaalen
 *  Copyright (C) 2005       Takashi Iwai
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include <unistd.h>

#include "alsa.h"
#include "mixer.h"
#include "pcm.h"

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

static const struct
{
	AFormat xmms;
	snd_pcm_format_t alsa;
} format_table[] =
{{FMT_S16_LE, SND_PCM_FORMAT_S16_LE},
 {FMT_S16_BE, SND_PCM_FORMAT_S16_BE},
 {FMT_S16_NE, SND_PCM_FORMAT_S16},
 {FMT_U16_LE, SND_PCM_FORMAT_U16_LE},
 {FMT_U16_BE, SND_PCM_FORMAT_U16_BE},
 {FMT_U16_NE, SND_PCM_FORMAT_U16},
 {FMT_U8, SND_PCM_FORMAT_U8},
 {FMT_S8, SND_PCM_FORMAT_S8},
};

OutputSampleKind alsa_sample_kind(snd_pcm_format_t format)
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

gboolean alsa_native_endian(snd_pcm_format_t format)
{
	if (format == SND_PCM_FORMAT_S16_LE || format == SND_PCM_FORMAT_U16_LE)
		return !IS_BIG_ENDIAN;
	if (format == SND_PCM_FORMAT_S16_BE || format == SND_PCM_FORMAT_U16_BE)
		return IS_BIG_ENDIAN;
	return TRUE;
}

static int xrun_recover(void)
{
	if (alsa_cfg.debug)
	{
		snd_pcm_status_t *alsa_status;
		snd_pcm_status_alloca(&alsa_status);
		if (snd_pcm_status(alsa_pcm, alsa_status) < 0)
			g_warning("xrun_recover(): snd_pcm_status() failed");
		else
		{
			printf("Status:\n");
			snd_pcm_status_dump(alsa_status, alsa_logs);
		}
	}
	return snd_pcm_prepare(alsa_pcm);
}

static int suspend_recover(void)
{
	int err;

	while ((err = snd_pcm_resume(alsa_pcm)) == -EAGAIN)
		sleep(1);
	if (err < 0)
	{
		g_warning("alsa_handle_error(): "
			  "snd_pcm_resume() failed.");
		return snd_pcm_prepare(alsa_pcm);
	}
	return err;
}

int alsa_handle_error(int err)
{
	switch (err)
	{
		case -EPIPE:
			return xrun_recover();
		case -ESTRPIPE:
			return suspend_recover();
	}

	return err;
}

snd_pcm_sframes_t alsa_get_avail(void)
{
	snd_pcm_sframes_t ret;

	if (alsa_pcm == NULL)
		return 0;

	while ((ret = snd_pcm_avail_update(alsa_pcm)) < 0)
	{
		ret = alsa_handle_error(ret);
		if (ret < 0)
		{
			g_warning("alsa_get_avail(): snd_pcm_avail_update() failed: %s",
				  snd_strerror(-ret));
			return 0;
		}
	}
	return ret;
}

void alsa_close_pcm(void)
{
	if (alsa_pcm)
	{
		int err;
		snd_pcm_drop(alsa_pcm);
		if ((err = snd_pcm_close(alsa_pcm)) < 0)
			g_warning("alsa_pcm_close() failed: %s",
				  snd_strerror(-err));
		alsa_pcm = NULL;
	}
}

struct snd_format *snd_format_from_xmms(AFormat fmt, int rate,
					       int channels)
{
	struct snd_format *f = g_malloc(sizeof(struct snd_format));
	int i;

	f->xmms_format = fmt;
	f->format = SND_PCM_FORMAT_UNKNOWN;

	for (i = 0; i < sizeof(format_table) / sizeof(format_table[0]); i++)
		if (format_table[i].xmms == fmt)
		{
			f->format = format_table[i].alsa;
			break;
		}

	for (i = 0; i < sizeof(format_table) / sizeof(format_table[0]); i++)
		if (format_table[i].alsa == f->format)
		{
			f->xmms_format = format_table[i].xmms;
			break;
		}

	f->rate = rate;
	f->channels = channels;
	f->sample_bits = snd_pcm_format_physical_width(f->format);
	f->bps = (rate * f->sample_bits * channels) >> 3;

	return f;
}

static int format_from_alsa(snd_pcm_format_t fmt)
{
	int i;
	for (i = 0; i < sizeof(format_table) / sizeof(format_table[0]); i++)
		if (format_table[i].alsa == fmt)
			return format_table[i].xmms;
	g_warning("Unsupported format: %s", snd_pcm_format_name(fmt));
	return -1;
}

int alsa_setup(struct snd_format *f)
{
	int err;
	snd_pcm_hw_params_t *hwparams;
	snd_pcm_sw_params_t *swparams;
	unsigned int alsa_buffer_time, alsa_period_time;
	snd_pcm_uframes_t alsa_buffer_size, alsa_period_size;

	alsa_debug("alsa_setup");

	g_free(alsa_outputf);
	alsa_outputf = snd_format_from_xmms(f->xmms_format, f->rate, f->channels);

	alsa_debug("Opening device: %s", alsa_cfg.pcm_device);
	if ((err = snd_pcm_open(&alsa_pcm, alsa_cfg.pcm_device,
				SND_PCM_STREAM_PLAYBACK,
				SND_PCM_NONBLOCK)) < 0)
	{
		g_warning("alsa_setup(): Failed to open pcm device (%s): %s",
			  alsa_cfg.pcm_device, snd_strerror(-err));
		alsa_pcm = NULL;
		g_free(alsa_outputf);
		alsa_outputf = NULL;
		return -1;
	}

	if (alsa_cfg.debug)
	{
		snd_pcm_info_t *info;
		int alsa_card, alsa_device, alsa_subdevice;

		snd_pcm_info_alloca(&info);
		snd_pcm_info(alsa_pcm, info);
		alsa_card =  snd_pcm_info_get_card(info);
		alsa_device = snd_pcm_info_get_device(info);
		alsa_subdevice = snd_pcm_info_get_subdevice(info);
		printf("Card %i, Device %i, Subdevice %i\n",
		       alsa_card, alsa_device, alsa_subdevice);
	}

	snd_pcm_hw_params_alloca(&hwparams);

	if ((err = snd_pcm_hw_params_any(alsa_pcm, hwparams)) < 0)
	{
		g_warning("alsa_setup(): No configuration available for "
			  "playback: %s", snd_strerror(-err));
		return -1;
	}

	if ((err = snd_pcm_hw_params_set_access(alsa_pcm, hwparams,
						SND_PCM_ACCESS_RW_INTERLEAVED)) < 0)
	{
		g_warning("alsa_setup(): Cannot set direct write mode: %s",
			  snd_strerror(-err));
		return -1;
	}

	if ((err = snd_pcm_hw_params_set_format(alsa_pcm, hwparams,
						alsa_outputf->format)) < 0)
	{
		snd_pcm_format_t formats[] = {SND_PCM_FORMAT_S16_LE,
					      SND_PCM_FORMAT_S16_BE,
					      SND_PCM_FORMAT_U8};
		int i;

		for (i = 0; i < sizeof(formats) / sizeof(formats[0]); i++)
		{
			if (snd_pcm_hw_params_set_format(alsa_pcm, hwparams,
							 formats[i]) == 0)
			{
				alsa_outputf->format = formats[i];
				break;
			}
		}
		if (alsa_outputf->format != f->format)
		{
			alsa_outputf->xmms_format =
				format_from_alsa(alsa_outputf->format);
			alsa_debug("Converting format from %d to %d",
				   f->xmms_format, alsa_outputf->xmms_format);
			if (alsa_outputf->xmms_format < 0)
				return -1;
			alsa_convert_func =
				xmms_convert_get_func(alsa_outputf->xmms_format,
						      f->xmms_format);
			if (alsa_convert_func == NULL)
				return -1;
		}
		else
		{
			g_warning("alsa_setup(): Sample format not "
				  "available for playback: %s",
				  snd_strerror(-err));
			return -1;
		}
	}

	snd_pcm_hw_params_set_channels_near(alsa_pcm, hwparams,
					   &alsa_outputf->channels);
	if (alsa_outputf->channels != f->channels)
	{
		alsa_debug("Converting channels from %d to %d",
			   f->channels, alsa_outputf->channels);
		alsa_stereo_convert_func =
			xmms_convert_get_channel_func(alsa_outputf->xmms_format,
						      alsa_outputf->channels,
						      f->channels);
		if (alsa_stereo_convert_func == NULL)
			return -1;
	}

	snd_pcm_hw_params_set_rate_near(alsa_pcm, hwparams, &alsa_outputf->rate, 0);
	if (alsa_outputf->rate == 0)
	{
		g_warning("alsa_setup(): No usable samplerate available.");
		return -1;
	}
	if (alsa_outputf->rate != f->rate)
	{
		alsa_debug("Converting samplerate from %d to %d",
			   f->rate, alsa_outputf->rate);
		alsa_frequency_convert_func =
			xmms_convert_get_frequency_func(alsa_outputf->xmms_format,
							alsa_outputf->channels);
		if (alsa_frequency_convert_func == NULL)
			return -1;
	}

	alsa_outputf->sample_bits = snd_pcm_format_physical_width(alsa_outputf->format);
	alsa_outputf->bps = (alsa_outputf->rate * alsa_outputf->sample_bits *
			alsa_outputf->channels) >> 3;

	alsa_buffer_time = alsa_cfg.buffer_time * 1000;
	if ((err = snd_pcm_hw_params_set_buffer_time_near(alsa_pcm, hwparams,
							  &alsa_buffer_time, 0)) < 0)
	{
		g_warning("alsa_setup(): Set buffer time failed: %s.",
			  snd_strerror(-err));
		return -1;
	}

	alsa_period_time = alsa_cfg.period_time * 1000;
	if ((err = snd_pcm_hw_params_set_period_time_near(alsa_pcm, hwparams,
							  &alsa_period_time, 0)) < 0)
	{
		g_warning("alsa_setup(): Set period time failed: %s.",
			  snd_strerror(-err));
		return -1;
	}

	if (snd_pcm_hw_params(alsa_pcm, hwparams) < 0)
	{
		if (alsa_cfg.debug)
			snd_pcm_hw_params_dump(hwparams, alsa_logs);
		g_warning("alsa_setup(): Unable to install hw params");
		return -1;
	}

	if ((err = snd_pcm_hw_params_get_buffer_size(hwparams,
						     &alsa_buffer_size)) < 0)
	{
		g_warning("alsa_setup(): snd_pcm_hw_params_get_buffer_size() "
			  "failed: %s",
			  snd_strerror(-err));
		return -1;
	}

	if ((err = snd_pcm_hw_params_get_period_size(hwparams,
						     &alsa_period_size, 0)) < 0)
	{
		g_warning("alsa_setup(): snd_pcm_hw_params_get_period_size() "
			  "failed: %s",
			  snd_strerror(-err));
		return -1;
	}

	alsa_can_pause = snd_pcm_hw_params_can_pause(hwparams);
	alsa_debug("can pause: %d", alsa_can_pause);

	snd_pcm_sw_params_alloca(&swparams);
	snd_pcm_sw_params_current(alsa_pcm, swparams);

	if ((err = snd_pcm_sw_params_set_start_threshold(alsa_pcm,
			swparams, alsa_buffer_size - alsa_period_size) < 0))
		g_warning("alsa_setup(): setting start "
			  "threshold failed: %s", snd_strerror(-err));
	if (snd_pcm_sw_params(alsa_pcm, swparams) < 0)
	{
		g_warning("alsa_setup(): Unable to install sw params");
		return -1;
	}

	if (alsa_cfg.debug)
	{
		snd_pcm_sw_params_dump(swparams, alsa_logs);
		snd_pcm_dump(alsa_pcm, alsa_logs);
	}

	alsa_hw_buffer_size = snd_pcm_frames_to_bytes(alsa_pcm, alsa_buffer_size);
	alsa_hw_period_size = snd_pcm_frames_to_bytes(alsa_pcm, alsa_period_size);
	if (alsa_inputf->bps != alsa_outputf->bps)
	{
		int align = (alsa_inputf->sample_bits * alsa_inputf->channels) / 8;
		alsa_hw_buffer_size_in = ((guint64)alsa_hw_buffer_size * alsa_inputf->bps +
				     alsa_outputf->bps/2) / alsa_outputf->bps;
		alsa_hw_period_size_in = ((guint64)alsa_hw_period_size * alsa_inputf->bps +
				     alsa_outputf->bps/2) / alsa_outputf->bps;
		alsa_hw_buffer_size_in -= alsa_hw_buffer_size_in % align;
		alsa_hw_period_size_in -= alsa_hw_period_size_in % align;
	}
	else
	{
		alsa_hw_buffer_size_in = alsa_hw_buffer_size;
		alsa_hw_period_size_in = alsa_hw_period_size;
	}

	alsa_debug("Device setup: buffer time: %i, size: %i.",
		   alsa_buffer_time, alsa_hw_buffer_size);
	alsa_debug("Device setup: period time: %i, size: %i.",
		   alsa_period_time, alsa_hw_period_size);
	alsa_debug("bits per sample: %i; frame size: %i; Bps: %i",
		   snd_pcm_format_physical_width(alsa_outputf->format),
		   (int)snd_pcm_frames_to_bytes(alsa_pcm, 1), alsa_outputf->bps);

	return 0;
}

void alsa_formats_free(void)
{
	g_free(alsa_inputf);
	alsa_inputf = NULL;
	g_free(alsa_effectf);
	alsa_effectf = NULL;
	g_free(alsa_outputf);
	alsa_outputf = NULL;
}
