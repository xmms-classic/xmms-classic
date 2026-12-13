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

#include "fft.h"
#include "vis_frame.h"

static gint16 frame_pcm[2][VIS_FRAME_PCM_SAMPLES];
static gint frame_nch;
static gboolean frame_valid;

void vis_frame_capture(gint16 pcm_data[2][VIS_FRAME_PCM_SAMPLES], gint nch)
{
	if (!pcm_data || nch < 1)
		return;
	memcpy(frame_pcm, pcm_data, sizeof (frame_pcm));
	frame_nch = nch;
	frame_valid = TRUE;
}

void vis_frame_clear(void)
{
	frame_valid = FALSE;
	frame_nch = 0;
}

gboolean vis_frame_available(void)
{
	return frame_valid;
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

	if (!state)
		state = fft_init();
	fft_perform(src, tmp_out, state);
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
	memset(pcm, 0, 2 * VIS_FRAME_PCM_SAMPLES * sizeof (gint16));
	memset(freq, 0, 2 * VIS_FRAME_FREQ_BINS * sizeof (gint16));
	if (!frame_valid)
		return;
	if (want_pcm)
	{
		if (pcm_channels == 1)
			vis_calc_mono_pcm(pcm, frame_pcm, frame_nch);
		else
			vis_calc_stereo_pcm(pcm, frame_pcm, frame_nch);
	}
	if (want_freq)
	{
		if (freq_channels == 1)
			vis_calc_mono_freq(freq, frame_pcm, frame_nch);
		else
			vis_calc_stereo_freq(freq, frame_pcm, frame_nch);
	}
}
