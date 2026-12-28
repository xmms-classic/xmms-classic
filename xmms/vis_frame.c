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

typedef struct
{
	gint time_ms;
	gint nch;
	gint length;
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
} VisFrameSlot;

static gint16 frame_pcm[2][VIS_FRAME_PCM_SAMPLES];
static gint frame_nch;
static gint frame_length;
static gboolean frame_valid;
static VisFrameSlot frame_ring[VIS_FRAME_RING_CAPACITY];
static guint ring_start;
static guint ring_count;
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
	frame_length = VIS_FRAME_PCM_SAMPLES;
	frame_valid = TRUE;
	G_UNLOCK(frame_lock);
	xmms_trace_stage_waited("vis.capture", start);
}

void vis_frame_push(gint time_ms, const void *pcm_data, gint nch,
		    gint length)
{
	VisFrameSlot *slot;
	gchar detail[32];
	guint index;
	gint64 start = 0;

	if (!pcm_data || nch < 1)
		return;
	if (xmms_trace_enabled())
	{
		g_snprintf(detail, sizeof (detail), "nch=%d", nch);
		xmms_trace_stage("vis.audio-arrival", detail);
		start = g_get_monotonic_time();
	}
	G_LOCK(frame_lock);
	if (ring_count == VIS_FRAME_RING_CAPACITY)
	{
		index = ring_start;
		ring_start = (ring_start + 1) % VIS_FRAME_RING_CAPACITY;
	}
	else
	{
		index = (ring_start + ring_count) % VIS_FRAME_RING_CAPACITY;
		ring_count++;
	}
	slot = &frame_ring[index];
	slot->time_ms = time_ms;
	slot->nch = nch;
	slot->length = CLAMP(length, 0, VIS_FRAME_PCM_SAMPLES);
	memcpy(slot->pcm, pcm_data, sizeof (slot->pcm));
	memcpy(frame_pcm, slot->pcm, sizeof (frame_pcm));
	frame_nch = slot->nch;
	frame_length = slot->length;
	frame_valid = TRUE;
	G_UNLOCK(frame_lock);
	xmms_trace_stage_waited("vis.capture", start);
}

static gboolean copy_frame_locked(gint time_ms,
				  gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
				  gint *nch, gint *length)
{
	gint best = -1;
	gint best_time = 0;
	guint i;

	for (i = 0; i < ring_count; i++)
	{
		guint index = (ring_start + i) % VIS_FRAME_RING_CAPACITY;

		if (frame_ring[index].time_ms <= time_ms &&
		    (best < 0 || frame_ring[index].time_ms >= best_time))
		{
			best = (gint) index;
			best_time = frame_ring[index].time_ms;
		}
	}
	if (best < 0)
	{
		if (nch)
			*nch = 0;
		if (length)
			*length = 0;
		return FALSE;
	}
	if (pcm)
		memcpy(pcm, frame_ring[best].pcm, sizeof (frame_pcm));
	if (nch)
		*nch = frame_ring[best].nch;
	if (length)
		*length = frame_ring[best].length;
	return TRUE;
}

gboolean vis_frame_select(gint time_ms)
{
	gboolean found;

	G_LOCK(frame_lock);
	found = copy_frame_locked(time_ms, frame_pcm, &frame_nch,
				  &frame_length);
	frame_valid = found;
	G_UNLOCK(frame_lock);
	return found;
}

gboolean vis_frame_select_copy(gint time_ms,
			       gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
			       gint *nch, gint *length)
{
	gboolean found;

	G_LOCK(frame_lock);
	found = copy_frame_locked(time_ms, pcm, nch, length);
	G_UNLOCK(frame_lock);
	return found;
}

gboolean vis_frame_selected(gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
			    gint *nch, gint *length)
{
	gboolean valid;

	G_LOCK(frame_lock);
	valid = frame_valid;
	if (valid)
	{
		if (pcm)
			memcpy(pcm, frame_pcm, sizeof (frame_pcm));
		if (nch)
			*nch = frame_nch;
		if (length)
			*length = frame_length;
	}
	G_UNLOCK(frame_lock);
	return valid;
}

void vis_frame_clear(void)
{
	G_LOCK(frame_lock);
	frame_valid = FALSE;
	frame_nch = 0;
	frame_length = 0;
	ring_start = 0;
	ring_count = 0;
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

static void compute_frame(gint16 frame[2][VIS_FRAME_PCM_SAMPLES], gint nch,
			  gboolean want_pcm, gint pcm_channels,
			  gboolean want_freq, gint freq_channels,
			  gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
			  gint16 freq[2][VIS_FRAME_FREQ_BINS])
{
	if (want_pcm)
	{
		if (pcm_channels == 1)
			vis_calc_mono_pcm(pcm, frame, nch);
		else
			vis_calc_stereo_pcm(pcm, frame, nch);
	}
	if (want_freq)
	{
		if (freq_channels == 1)
			vis_calc_mono_freq(freq, frame, nch);
		else
			vis_calc_stereo_freq(freq, frame, nch);
	}
}

void vis_frame_compute(gboolean want_pcm, gint pcm_channels,
		       gboolean want_freq, gint freq_channels,
		       gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
		       gint16 freq[2][VIS_FRAME_FREQ_BINS])
{
	gint16 frame_copy[2][VIS_FRAME_PCM_SAMPLES];
	gint nch = 0;
	gboolean valid;

	memset(pcm, 0, sizeof (gint16) * 2 * VIS_FRAME_PCM_SAMPLES);
	memset(freq, 0, sizeof (gint16) * 2 * VIS_FRAME_FREQ_BINS);
	G_LOCK(frame_lock);
	valid = frame_valid;
	if (valid)
	{
		nch = frame_nch;
		memcpy(frame_copy, frame_pcm, sizeof (frame_copy));
	}
	G_UNLOCK(frame_lock);
	if (valid)
		compute_frame(frame_copy, nch, want_pcm, pcm_channels,
			      want_freq, freq_channels, pcm, freq);
}

gboolean vis_frame_select_compute(gint time_ms, gboolean want_pcm,
				  gint pcm_channels, gboolean want_freq,
				  gint freq_channels,
				  gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
				  gint16 freq[2][VIS_FRAME_FREQ_BINS])
{
	gint16 frame_copy[2][VIS_FRAME_PCM_SAMPLES];
	gint nch = 0;
	gboolean found;

	memset(pcm, 0, sizeof (gint16) * 2 * VIS_FRAME_PCM_SAMPLES);
	memset(freq, 0, sizeof (gint16) * 2 * VIS_FRAME_FREQ_BINS);
	G_LOCK(frame_lock);
	found = copy_frame_locked(time_ms, frame_copy, &nch, NULL);
	G_UNLOCK(frame_lock);
	if (found)
		compute_frame(frame_copy, nch, want_pcm, pcm_channels,
			      want_freq, freq_channels, pcm, freq);
	return found;
}
