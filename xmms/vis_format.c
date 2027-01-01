/*  XMMS - Cross-platform multimedia player
 *
 *  Shared per-frame visualization format cache.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "vis_format.h"

#include <math.h>
#include <string.h>

#include "libxmms/trace.h"
#include "fft.h"

#define VIS_FORMAT_CACHE_SIZE 8

typedef struct
{
	guint64 serial;
	guint formats;
	guint64 used;
	gint16 pcm_mono[2][VIS_FRAME_PCM_SAMPLES];
	gint16 pcm_stereo[2][VIS_FRAME_PCM_SAMPLES];
	gint16 freq_mono[2][VIS_FRAME_FREQ_BINS];
	gint16 freq_stereo[2][VIS_FRAME_FREQ_BINS];
}
VisFormatEntry;

G_LOCK_DEFINE_STATIC(format_lock);
G_LOCK_DEFINE_STATIC(fft_lock);

static VisFormatEntry format_cache[VIS_FORMAT_CACHE_SIZE];
static guint64 format_clock;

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
	xmms_trace_stage("vis.transform", NULL);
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

guint vis_format_mask(const VisFormatRequest *request)
{
	guint mask = 0;

	if (!request)
		return 0;
	if (request->pcm)
		mask |= request->pcm_channels == 1 ? VIS_FORMAT_PCM_MONO :
			VIS_FORMAT_PCM_STEREO;
	if (request->freq)
		mask |= request->freq_channels == 1 ? VIS_FORMAT_FREQ_MONO :
			VIS_FORMAT_FREQ_STEREO;
	return mask;
}

static VisFormatEntry *find_entry_locked(guint64 serial)
{
	guint i;

	for (i = 0; i < VIS_FORMAT_CACHE_SIZE; i++)
		if (format_cache[i].serial == serial)
			return &format_cache[i];
	return NULL;
}

static VisFormatEntry *entry_locked(guint64 serial)
{
	VisFormatEntry *entry = find_entry_locked(serial);
	VisFormatEntry *victim = &format_cache[0];
	guint i;

	if (entry)
		return entry;
	for (i = 0; i < VIS_FORMAT_CACHE_SIZE; i++)
	{
		if (format_cache[i].serial == 0)
		{
			victim = &format_cache[i];
			break;
		}
		if (format_cache[i].used < victim->used)
			victim = &format_cache[i];
	}
	memset(victim, 0, sizeof (*victim));
	victim->serial = serial;
	return victim;
}

static void compute_bit_locked(VisFormatEntry *entry,
			       gint16 raw[2][VIS_FRAME_PCM_SAMPLES],
			       gint nch, guint bit)
{
	const gchar *detail;

	switch (bit)
	{
	case VIS_FORMAT_PCM_MONO:
		vis_calc_mono_pcm(entry->pcm_mono, raw, nch);
		detail = "format=pcm-mono";
		break;
	case VIS_FORMAT_PCM_STEREO:
		vis_calc_stereo_pcm(entry->pcm_stereo, raw, nch);
		detail = "format=pcm-stereo";
		break;
	case VIS_FORMAT_FREQ_MONO:
		vis_calc_mono_freq(entry->freq_mono, raw, nch);
		detail = "format=freq-mono";
		break;
	case VIS_FORMAT_FREQ_STEREO:
		vis_calc_stereo_freq(entry->freq_stereo, raw, nch);
		detail = "format=freq-stereo";
		break;
	default:
		return;
	}
	entry->formats |= bit;
	xmms_trace_stage("vis.frame-format", detail);
}

static void compute_mask_locked(VisFormatEntry *entry,
				gint16 raw[2][VIS_FRAME_PCM_SAMPLES],
				gint nch, guint mask)
{
	static const guint bits[] = {
		VIS_FORMAT_PCM_MONO, VIS_FORMAT_PCM_STEREO,
		VIS_FORMAT_FREQ_MONO, VIS_FORMAT_FREQ_STEREO
	};
	guint i;

	for (i = 0; i < G_N_ELEMENTS(bits); i++)
	{
		guint bit = bits[i];

		if ((mask & bit) && !(entry->formats & bit))
			compute_bit_locked(entry, raw, nch, bit);
	}
}

static void copy_formats_locked(const VisFormatEntry *entry, guint mask,
				gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
				gint16 freq[2][VIS_FRAME_FREQ_BINS])
{
	if (pcm && (mask & VIS_FORMAT_PCM_BOTH))
		memcpy(pcm, (mask & VIS_FORMAT_PCM_MONO) ?
		       entry->pcm_mono : entry->pcm_stereo, sizeof (entry->pcm_mono));
	if (freq && (mask & VIS_FORMAT_FREQ_BOTH))
		memcpy(freq, (mask & VIS_FORMAT_FREQ_MONO) ?
		       entry->freq_mono : entry->freq_stereo, sizeof (entry->freq_mono));
}

void vis_format_compute(guint64 serial,
			gint16 raw[2][VIS_FRAME_PCM_SAMPLES], gint nch,
			const VisFormatRequest *request,
			gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
			gint16 freq[2][VIS_FRAME_FREQ_BINS])
{
	VisFormatEntry *entry;
	guint mask = vis_format_mask(request);

	if (pcm)
		memset(pcm, 0,
		       sizeof (gint16) * 2 * VIS_FRAME_PCM_SAMPLES);
	if (freq)
		memset(freq, 0,
		       sizeof (gint16) * 2 * VIS_FRAME_FREQ_BINS);
	if (!mask)
		return;
	if (!serial)
	{
		VisFormatEntry uncached = { 0 };

		compute_mask_locked(&uncached, raw, nch, mask);
		copy_formats_locked(&uncached, mask, pcm, freq);
		return;
	}
	G_LOCK(format_lock);
	entry = entry_locked(serial);
	compute_mask_locked(entry, raw, nch, mask);
	entry->used = ++format_clock;
	copy_formats_locked(entry, mask, pcm, freq);
	G_UNLOCK(format_lock);
}

void vis_format_prepare(guint64 serial,
			gint16 raw[2][VIS_FRAME_PCM_SAMPLES], gint nch,
			guint mask)
{
	VisFormatEntry *entry;

	if (!serial || !mask)
		return;
	G_LOCK(format_lock);
	entry = entry_locked(serial);
	compute_mask_locked(entry, raw, nch, mask);
	entry->used = ++format_clock;
	G_UNLOCK(format_lock);
}

gboolean vis_format_read(guint64 serial,
			 const VisFormatRequest *request,
			 gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
			 gint16 freq[2][VIS_FRAME_FREQ_BINS])
{
	VisFormatEntry *entry;
	gboolean ready = FALSE;
	guint mask = vis_format_mask(request);

	if (pcm)
		memset(pcm, 0,
		       sizeof (gint16) * 2 * VIS_FRAME_PCM_SAMPLES);
	if (freq)
		memset(freq, 0,
		       sizeof (gint16) * 2 * VIS_FRAME_FREQ_BINS);
	if (!serial || !mask)
		return FALSE;
	G_LOCK(format_lock);
	entry = find_entry_locked(serial);
	if (entry && (entry->formats & mask) == mask)
	{
		copy_formats_locked(entry, mask, pcm, freq);
		entry->used = ++format_clock;
		ready = TRUE;
	}
	G_UNLOCK(format_lock);
	return ready;
}

void vis_format_clear(void)
{
	G_LOCK(format_lock);
	memset(format_cache, 0, sizeof (format_cache));
	format_clock = 0;
	G_UNLOCK(format_lock);
}

static void clear_format_buffers(gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
				 gint16 freq[2][VIS_FRAME_FREQ_BINS])
{
	if (pcm)
		memset(pcm, 0,
		       sizeof (gint16) * 2 * VIS_FRAME_PCM_SAMPLES);
	if (freq)
		memset(freq, 0,
		       sizeof (gint16) * 2 * VIS_FRAME_FREQ_BINS);
}

void vis_frame_compute_frame(guint64 serial,
			     gint16 raw[2][VIS_FRAME_PCM_SAMPLES],
			     gint nch, const VisFormatRequest *request,
			     gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
			     gint16 freq[2][VIS_FRAME_FREQ_BINS])
{
	vis_format_compute(serial, raw, nch, request, pcm, freq);
}

void vis_frame_compute(gboolean want_pcm, gint pcm_channels,
		       gboolean want_freq, gint freq_channels,
		       gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
		       gint16 freq[2][VIS_FRAME_FREQ_BINS])
{
	VisFormatRequest request = {
		.pcm = want_pcm,
		.pcm_channels = pcm_channels,
		.freq = want_freq,
		.freq_channels = freq_channels,
	};
	gint16 frame_copy[2][VIS_FRAME_PCM_SAMPLES];
	gint nch = 0;
	guint64 serial = 0;

	if (!vis_frame_selected_snapshot(frame_copy, &nch, &serial))
		clear_format_buffers(pcm, freq);
	else
		vis_format_compute(serial, frame_copy, nch, &request, pcm,
				   freq);
}

gboolean vis_frame_select_compute(gint time_ms,
				  const VisFormatRequest *request,
				  gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
				  gint16 freq[2][VIS_FRAME_FREQ_BINS],
				  guint64 *serial_out)
{
	gint16 frame_copy[2][VIS_FRAME_PCM_SAMPLES];
	gint nch = 0;
	guint64 serial = 0;
	gboolean found;

	found = vis_frame_due_frame(time_ms, frame_copy, &nch, &serial);
	if (found)
		vis_format_compute(serial, frame_copy, nch, request, pcm,
				   freq);
	else
		clear_format_buffers(pcm, freq);
	if (serial_out)
		*serial_out = found ? serial : 0;
	return found;
}

gboolean vis_frame_read_prepared_serial(
	gint time_ms, const VisFormatRequest *request,
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
	gint16 freq[2][VIS_FRAME_FREQ_BINS], guint64 *serial)
{
	guint64 due_serial = 0;
	gboolean found;

	found = vis_frame_due_frame(time_ms, NULL, NULL, &due_serial);
	if (!found || !due_serial)
	{
		if (serial)
			*serial = 0;
		clear_format_buffers(pcm, freq);
		return FALSE;
	}
	if (!vis_format_read(due_serial, request, pcm, freq))
	{
		if (serial)
			*serial = 0;
		return FALSE;
	}
	if (serial)
		*serial = due_serial;
	return TRUE;
}

gboolean vis_frame_read_prepared(gint time_ms,
				 const VisFormatRequest *request,
				 gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
				 gint16 freq[2][VIS_FRAME_FREQ_BINS])
{
	return vis_frame_read_prepared_serial(time_ms, request, pcm, freq,
					      NULL);
}
