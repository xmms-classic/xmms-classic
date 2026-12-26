/*  XMMS - Cross-platform multimedia player
 *
 *  Visualization frame math shared by in-process vis plugins and vis
 *  clients. Pure buffer code: no toolkit, no display server.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <math.h>
#include <string.h>

#include "libxmms/trace.h"
#include "fft.h"
#include "vis_frame.h"

G_LOCK_DEFINE_STATIC(frame_lock);
G_LOCK_DEFINE_STATIC(fft_lock);

static gint16 frame_pcm[2][VIS_FRAME_PCM_SAMPLES];
static gint frame_nch;
static gboolean frame_valid;
static gchar *frame_title;
static guint16 title_revision = 1;

void vis_frame_set_title(const gchar *title)
{
	G_LOCK(frame_lock);
	if (g_strcmp0(frame_title, title) != 0)
	{
		g_free(frame_title);
		frame_title = g_strdup(title);
		if (++title_revision < 2)
			title_revision = 2;
	}
	G_UNLOCK(frame_lock);
}

guint16 vis_frame_read_title(guint16 revision, gchar *dest, gsize size)
{
	G_LOCK(frame_lock);
	if (revision != title_revision)
	{
		g_strlcpy(dest, frame_title ? frame_title : "", size);
		revision = title_revision;
	}
	G_UNLOCK(frame_lock);
	return revision;
}

void vis_frame_capture(const void *pcm_data, gint nch)
{
	gchar detail[32];

	if (!pcm_data || nch < 1)
		return;
	gint64 start = 0;
	if (xmms_trace_enabled())
	{
		g_snprintf(detail, sizeof (detail), "nch=%d", nch);
		xmms_trace_stage("vis.audio-arrival", detail);
		start = g_get_monotonic_time();
	}
	G_LOCK(frame_lock);
	memcpy(frame_pcm, pcm_data, sizeof (frame_pcm));
	frame_nch = nch;
	frame_valid = TRUE;
	G_UNLOCK(frame_lock);
	xmms_trace_stage_waited("vis.capture", start);
}

void vis_frame_clear(void)
{
	G_LOCK(frame_lock);
	frame_valid = FALSE;
	frame_nch = 0;
	G_UNLOCK(frame_lock);
}

gboolean vis_frame_available(void)
{
	gboolean valid;

	G_LOCK(frame_lock);
	valid = frame_valid;
	G_UNLOCK(frame_lock);
	return valid;
}

void vis_calc_stereo_pcm(gint16 dest[2][VIS_FRAME_PCM_SAMPLES],
			 gint16 src[2][VIS_FRAME_PCM_SAMPLES], gint nch)
{
	memcpy(dest[0], src[0], VIS_FRAME_PCM_SAMPLES * sizeof (gint16));
	if (nch == 1)
		memcpy(dest[1], src[0],
		       VIS_FRAME_PCM_SAMPLES * sizeof (gint16));
	else
		memcpy(dest[1], src[1],
		       VIS_FRAME_PCM_SAMPLES * sizeof (gint16));
}

void vis_calc_mono_pcm(gint16 dest[2][VIS_FRAME_PCM_SAMPLES],
		       gint16 src[2][VIS_FRAME_PCM_SAMPLES], gint nch)
{
	gint i;
	gint16 *d, *sl, *sr;

	if (nch == 1)
	{
		memcpy(dest[0], src[0],
		       VIS_FRAME_PCM_SAMPLES * sizeof (gint16));
		return;
	}
	d = dest[0];
	sl = src[0];
	sr = src[1];
	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++)
		*(d++) = (*(sl++) + *(sr++)) >> 1;
}

static void calc_freq(gint16 *dest, gint16 *src)
{
	static fft_state *state = NULL;
	gfloat tmp_out[VIS_FRAME_FREQ_BINS + 1];
	gint i;

	G_LOCK(fft_lock);
	if (!state)
		state = fft_init();
	fft_perform(src, tmp_out, state);
	G_UNLOCK(fft_lock);
	for (i = 0; i < VIS_FRAME_FREQ_BINS; i++)
		dest[i] = ((gint) sqrt(tmp_out[i + 1])) >> 8;
}

void vis_calc_mono_freq(gint16 dest[2][VIS_FRAME_FREQ_BINS],
			gint16 src[2][VIS_FRAME_PCM_SAMPLES], gint nch)
{
	gint i;
	gint16 *d, *sl, *sr, tmp[VIS_FRAME_PCM_SAMPLES];

	if (nch == 1)
	{
		calc_freq(dest[0], src[0]);
		return;
	}
	d = tmp;
	sl = src[0];
	sr = src[1];
	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++)
		*(d++) = (*(sl++) + *(sr++)) >> 1;
	calc_freq(dest[0], tmp);
}

void vis_calc_stereo_freq(gint16 dest[2][VIS_FRAME_FREQ_BINS],
			  gint16 src[2][VIS_FRAME_PCM_SAMPLES], gint nch)
{
	calc_freq(dest[0], src[0]);
	if (nch == 2)
		calc_freq(dest[1], src[1]);
	else
		memcpy(dest[1], dest[0],
		       VIS_FRAME_FREQ_BINS * sizeof (gint16));
}

void vis_frame_compute(gboolean want_pcm, gint pcm_channels,
		       gboolean want_freq, gint freq_channels,
		       gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
		       gint16 freq[2][VIS_FRAME_FREQ_BINS])
{
	gint16 frame_copy[2][VIS_FRAME_PCM_SAMPLES];
	gint nch;
	gboolean valid;

	memset(pcm, 0, 2 * VIS_FRAME_PCM_SAMPLES * sizeof (gint16));
	memset(freq, 0, 2 * VIS_FRAME_FREQ_BINS * sizeof (gint16));
	G_LOCK(frame_lock);
	valid = frame_valid;
	nch = frame_nch;
	if (valid)
		memcpy(frame_copy, frame_pcm, sizeof (frame_copy));
	G_UNLOCK(frame_lock);
	if (!valid)
		return;
	if (want_pcm)
	{
		if (pcm_channels == 1)
			vis_calc_mono_pcm(pcm, frame_copy, nch);
		else
			vis_calc_stereo_pcm(pcm, frame_copy, nch);
	}
	if (want_freq)
	{
		if (freq_channels == 1)
			vis_calc_mono_freq(freq, frame_copy, nch);
		else
			vis_calc_stereo_freq(freq, frame_copy, nch);
	}
}
