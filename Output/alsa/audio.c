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

#include "alsa.h"
#include "mixer.h"
#include "pcm.h"
#include "output_core.h"
#include <poll.h>
#include <pthread.h>
#include <libxmms/xconvert.h>

#ifndef ALSA_AFTER_SNAPSHOT
#define ALSA_AFTER_SNAPSHOT()
#endif

static gboolean paused;
static gboolean alsa_gone;
static output_core *core;
static struct xmms_convert_buffers *convertb;

static pthread_mutex_t alsa_mutex = PTHREAD_MUTEX_INITIALIZER;

int alsa_playing(void)
{
	gboolean paused_snapshot;
	snd_pcm_state_t state;
	if (!core || !output_core_is_going(core) || alsa_pcm == NULL)
		return FALSE;
	for (;;)
	{
		pthread_mutex_lock(&alsa_mutex);
		paused_snapshot = paused;
		state = snd_pcm_state(alsa_pcm);
		pthread_mutex_unlock(&alsa_mutex);
		ALSA_AFTER_SNAPSHOT();
		if (output_core_unpause_pending(core))
			return output_core_playing(core);
		if (paused_snapshot && !output_core_is_paused(core))
			continue;
		/* A paused, dropped or suspended device holds or loses the
		   queued audio without playing it; the core decides the drain. */
		if (state == SND_PCM_STATE_XRUN)
			return output_core_used(core) > 0;
		return output_core_playing(core);
	}
}

static void alsa_fill_format(struct snd_format *f, OutputCoreFormat *out)
{
	output_core_format_set(out, f->format, f->rate, f->channels,
			       f->bps, alsa_sample_kind(f->format),
			       alsa_native_endian(f->format));
}

static void alsa_sync_core_formats(void)
{
	OutputCoreFormat in, eff, out;
	if (!core || !alsa_inputf || !alsa_effectf || !alsa_outputf)
		return;
	alsa_fill_format(alsa_inputf, &in);
	alsa_fill_format(alsa_effectf, &eff);
	alsa_fill_format(alsa_outputf, &out);
	output_core_set_formats(core, &in, &eff, &out);
	output_core_set_written_bps(core, alsa_inputf->bps);
}

int alsa_free(void)
{
	return core ? output_core_free(core) : 0;
}

static void alsa_do_pause(gboolean p)
{
	if (paused == p)
		return;
	if (alsa_pcm && alsa_can_pause)
		snd_pcm_pause(alsa_pcm, p);
	else if (alsa_pcm && p)
	{
		snd_pcm_drop(alsa_pcm);
		snd_pcm_prepare(alsa_pcm);
	}
	paused = p;
}

void alsa_pause(short p)
{
	alsa_debug("alsa_pause");
	if (core)
		output_core_pause(core, p);
}

void alsa_close(void)
{
	if (!core && !convertb && !alsa_inputf)
		return;
	alsa_debug("Closing device");
	if (core)
	{
		output_core_stop(core);
		output_core_destroy(core);
		core = NULL;
	}
	else
		alsa_close_pcm();
	alsa_cleanup_mixer();
	xmms_convert_buffers_destroy(convertb);
	convertb = NULL;
	alsa_formats_free();
	alsa_save_config();
	if (alsa_cfg.debug)
		snd_output_close(alsa_logs);
	alsa_debug("Device closed");
}

static gboolean alsa_reopen(void *ctx)
{
	(void) ctx;
	pthread_mutex_lock(&alsa_mutex);
	output_core_note_format_change(core);
	alsa_close_pcm();
	if (alsa_setup(alsa_effectf) < 0)
	{
		pthread_mutex_unlock(&alsa_mutex);
		return FALSE;
	}
	alsa_gone = FALSE;
	alsa_sync_core_formats();
	pthread_mutex_unlock(&alsa_mutex);
	return TRUE;
}

void alsa_flush(int time)
{
	if (!core)
		return;
	output_core_flush(core, time, TRUE, TRUE, TRUE);
	while (output_core_flush_pending(core) &&
	       output_core_is_going(core) && !output_core_failed(core))
		xmms_usleep(10000);
}

static void alsa_flush_pcm(void *ctx)
{
	(void) ctx;
	pthread_mutex_lock(&alsa_mutex);
	if (alsa_pcm)
	{
		snd_pcm_drop(alsa_pcm);
		snd_pcm_prepare(alsa_pcm);
	}
	pthread_mutex_unlock(&alsa_mutex);
}

/* alsa_mutex must be held with the device open. Classifies the device:
   the gone sentinel on terminal errors or dead states, buffered bytes
   on a usable measurement, -1 unknown. Terminal errors re-latch the
   gone memory; a successful measurement clears it. */
static int alsa_device_used_locked(void)
{
	snd_pcm_sframes_t delay;
	int err, used = -1;

	err = snd_pcm_delay(alsa_pcm, &delay);
	if (err == -ENODEV || err == -EBADFD)
		alsa_gone = TRUE;
	else if (!err && delay >= 0)
		alsa_gone = FALSE;
	if (err == -ENODEV || err == -EBADFD ||
	    snd_pcm_state(alsa_pcm) == SND_PCM_STATE_SETUP ||
	    snd_pcm_state(alsa_pcm) == SND_PCM_STATE_DISCONNECTED)
		used = OUTPUT_CORE_DEVICE_GONE;
	else if (!err && delay >= 0)
		used = snd_pcm_frames_to_bytes(alsa_pcm, delay);
	return used;
}

static int alsa_device_buffer_used(void *ctx)
{
	int used = -1;
	(void) ctx;
	pthread_mutex_lock(&alsa_mutex);
	if (alsa_pcm && !paused)
		used = alsa_device_used_locked();
	pthread_mutex_unlock(&alsa_mutex);
	return used;
}

int alsa_get_output_time(void)
{
	if (!output_core_is_going(core) || output_core_failed(core))
		return output_core_failed(core) ? -2 : 0;
	return core && alsa_pcm ? output_core_output_time(core) : 0;
}

int alsa_get_written_time(void)
{
	return core ? output_core_written_time(core) : 0;
}

static void alsa_effect_get_format(void *ctx, OutputCoreFormat *fmt)
{
	AFormat format;
	int frequency, channels;
	EffectPlugin *ep = NULL;
	(void) ctx;
	if (!alsa_inputf || !alsa_effectf)
		return;
	format = alsa_inputf->xmms_format;
	frequency = alsa_inputf->rate;
	channels = alsa_inputf->channels;
	if (effects_enabled() && (ep = get_current_effect_plugin()) &&
	    ep->query_format)
		ep->query_format(&format, &frequency, &channels);
	if (format != alsa_effectf->xmms_format ||
	    frequency != alsa_effectf->rate ||
	    channels != alsa_effectf->channels)
	{
		alsa_debug("Changing audio format for effect plugin");
		g_free(alsa_effectf);
		alsa_effectf = snd_format_from_xmms(format, frequency, channels);
	}

	alsa_fill_format(alsa_effectf, fmt);
}

static int alsa_effect_process(void *ctx, gpointer *data, int length)
{
	EffectPlugin *ep = NULL;
	gpointer buf = *data;
	(void) ctx;
	if (effects_enabled() && (ep = get_current_effect_plugin()) &&
	    ep->mod_samples)
		length = ep->mod_samples(&buf, length,
					 alsa_inputf->xmms_format,
					 alsa_inputf->rate,
					 alsa_inputf->channels);
	if (alsa_convert_func != NULL)
		length = alsa_convert_func(convertb, &buf, length);
	if (alsa_stereo_convert_func != NULL)
		length = alsa_stereo_convert_func(convertb, &buf, length);
	if (alsa_frequency_convert_func != NULL)
		length = alsa_frequency_convert_func(convertb, &buf, length,
						     alsa_effectf->rate,
						     alsa_outputf->rate);
	*data = buf;
	return length;
}

void alsa_write(gpointer data, int length)
{
	if (core)
		output_core_write(core, data, length);
}

static int alsa_write_chunk(void *ctx, const char *data, int length)
{
	snd_pcm_sframes_t written_frames;
	const char *src = data;
	char *scaled = NULL;
	gboolean busy = FALSE;
	int total = 0, used = -1;
	(void) ctx;
	pthread_mutex_lock(&alsa_mutex);
	if (!alsa_pcm)
	{
		pthread_mutex_unlock(&alsa_mutex);
		return 0;
	}

	if (alsa_cfg.soft_volume && alsa_outputf &&
	    (alsa_cfg.vol.left != 100 || alsa_cfg.vol.right != 100))
	{
		scaled = g_malloc(length);
		memcpy(scaled, src, length);
		alsa_volume_adjust(scaled, length,
				   alsa_outputf->xmms_format,
				   alsa_outputf->channels);
		src = scaled;
	}

	while (length > 0)
	{
		int frames = snd_pcm_bytes_to_frames(alsa_pcm, length);
		written_frames = snd_pcm_writei(alsa_pcm, src, frames);
		if (written_frames > 0)
		{
			int written = snd_pcm_frames_to_bytes(alsa_pcm,
							      written_frames);
			length -= written;
			src += written;
			total += written;
		}
		else
		{
			int err = alsa_handle_error((int) written_frames);
			if (err < 0)
			{
				/* Backpressure on a live device is not a failure. */
				if (err == -EAGAIN && total == 0)
				{
					used = alsa_device_used_locked();
					busy = used != OUTPUT_CORE_DEVICE_GONE &&
						snd_pcm_state(alsa_pcm) == SND_PCM_STATE_RUNNING;
				}
				if (busy)
					break;
				g_warning("alsa_write_chunk(): write error: %s",
					  snd_strerror(-err));
				break;
			}
		}
	}
	g_free(scaled);
	pthread_mutex_unlock(&alsa_mutex);
	return busy ? output_core_write_busy(core, used) : total;
}

static gboolean alsa_wait_writable(void *ctx, int timeout_us)
{
	gboolean ready = FALSE;
	struct pollfd *pfds;
	unsigned short *revents;
	int npfds, i, timeout_ms;
	(void) ctx;
	timeout_ms = MAX(timeout_us / 1000, 1);
	pthread_mutex_lock(&alsa_mutex);
	if (!alsa_pcm)
		goto out;
	/* Bypass polling for underruns, dead states and a remembered
	   error: the write rechecks whether the device has recovered. */
	if (alsa_gone || snd_pcm_state(alsa_pcm) == SND_PCM_STATE_PREPARED ||
	    snd_pcm_state(alsa_pcm) == SND_PCM_STATE_SETUP ||
	    snd_pcm_state(alsa_pcm) == SND_PCM_STATE_XRUN ||
	    snd_pcm_state(alsa_pcm) == SND_PCM_STATE_DISCONNECTED) {
		ready = TRUE;
		goto out;
	}

	npfds = snd_pcm_poll_descriptors_count(alsa_pcm);
	if (npfds <= 0)
	{
		ready = TRUE;
		goto out;
	}

	pfds = g_new0(struct pollfd, npfds);
	revents = g_new0(unsigned short, npfds);
	snd_pcm_poll_descriptors(alsa_pcm, pfds, npfds);
	if (poll(pfds, npfds, timeout_ms) > 0)
	{
		snd_pcm_poll_descriptors_revents(alsa_pcm, pfds, npfds,
						 revents);
		for (i = 0; i < npfds; i++)
			if (revents[i] & POLLOUT)
			{
				ready = TRUE;
				break;
			}
	}
	g_free(pfds);
	g_free(revents);
out:
	pthread_mutex_unlock(&alsa_mutex);
	return ready;
}

static void alsa_pause_begin(void *ctx)
{
	(void) ctx;
	pthread_mutex_lock(&alsa_mutex);
	alsa_do_pause(TRUE);
	pthread_mutex_unlock(&alsa_mutex);
}

static void alsa_unpause(void *ctx)
{
	(void) ctx;
	pthread_mutex_lock(&alsa_mutex);
	alsa_do_pause(FALSE);
	pthread_mutex_unlock(&alsa_mutex);
}

/* The ring emptied with a prepared device holding audio below its start
   threshold: a transient delay failure must not strand the track; only
   a successful zero delay keeps a genuinely empty device unstarted. */
static void alsa_after_drain(void *ctx)
{
	int used = -1;
	int attempt, err = -1;
	(void) ctx;
	pthread_mutex_lock(&alsa_mutex);
	if (alsa_pcm && snd_pcm_state(alsa_pcm) == SND_PCM_STATE_PREPARED)
	{
		for (attempt = 0; attempt < 3; attempt++)
		{
			if (attempt > 0)
				g_usleep(200);
			if ((used = alsa_device_used_locked()) != -1)
				break;
		}
		if (used != 0)
		{
			for (attempt = 0; attempt < 2 && err < 0; attempt++)
				err = snd_pcm_start(alsa_pcm);
			if (err < 0)
			{
				g_warning("alsa_after_drain(): snd_pcm_start() "
					  "failed: %s", snd_strerror(-err));
				snd_pcm_drop(alsa_pcm);
				output_core_fail(core);
			}
		}
	}
	pthread_mutex_unlock(&alsa_mutex);
}

static void alsa_close_device(void *ctx)
{
	(void) ctx;
	pthread_mutex_lock(&alsa_mutex);
	alsa_close_pcm();
	pthread_mutex_unlock(&alsa_mutex);
}

static const OutputCoreOps alsa_ops = {
	.write_chunk = alsa_write_chunk,
	.device_buffer_used = alsa_device_buffer_used,
	.wait_writable = alsa_wait_writable,
	.after_drain = alsa_after_drain,
	.reopen = alsa_reopen,
	.pause_begin = alsa_pause_begin,
	.unpause = alsa_unpause,
	.flush_begin = alsa_flush_pcm,
	.close_device = alsa_close_device,
};
static const OutputCoreEffectOps alsa_effect_ops = {
	.get_format = alsa_effect_get_format,
	.process = alsa_effect_process,
};
int alsa_open(AFormat fmt, int rate, int nch)
{
	gint thread_buffer_size, prebuffer_size;
	alsa_debug("Opening device");
	alsa_inputf = snd_format_from_xmms(fmt, rate, nch);
	alsa_effectf = snd_format_from_xmms(fmt, rate, nch);
	if (alsa_cfg.debug)
		snd_output_stdio_attach(&alsa_logs, stdout, 0);
	if (alsa_setup(alsa_inputf) < 0)
	{
		alsa_close();
		return 0;
	}
	alsa_gone = FALSE;

	if (!alsa_mixer_open())
		alsa_setup_mixer();
	convertb = xmms_convert_buffers_new();
	if (!core)
		core = output_core_new(&alsa_ops, NULL);
	output_core_set_effects(core, &alsa_effect_ops, NULL);
	alsa_sync_core_formats();
	paused = FALSE;
	thread_buffer_size = (guint64) alsa_cfg.thread_buffer_time *
		alsa_inputf->bps / 1000;
	if (thread_buffer_size < alsa_hw_buffer_size)
		thread_buffer_size = alsa_hw_buffer_size * 2;
	thread_buffer_size = MAX(thread_buffer_size, 8192);
	prebuffer_size = MAX(thread_buffer_size / 2, 8192);
	thread_buffer_size += alsa_hw_buffer_size;
	thread_buffer_size -= thread_buffer_size % alsa_hw_period_size;
	if (!output_core_start(core, thread_buffer_size, prebuffer_size, 0,
			       alsa_hw_period_size_in, FALSE, TRUE))
	{
		alsa_close();
		return 0;
	}

	return 1;
}
