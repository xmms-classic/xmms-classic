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
#include "vis_format.h"
#include "vis_frame.h"

#define VIS_FRAME_REQUEST_TTL (2 * G_USEC_PER_SEC)

G_LOCK_DEFINE_STATIC(frame_lock);
G_LOCK_DEFINE_STATIC(fft_lock);
G_LOCK_DEFINE_STATIC(request_lock);

typedef struct
{
	gint time_ms;
	gint nch;
	gint length;
	guint64 serial;
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
} VisFrameSlot;

static gint16 frame_pcm[2][VIS_FRAME_PCM_SAMPLES];
static gint frame_nch;
static gint frame_length;
static gboolean frame_valid;
static gboolean frame_explicit;
static guint64 frame_serial;
static guint64 serial_counter;
static VisFrameSlot frame_ring[VIS_FRAME_RING_CAPACITY];
static guint ring_start;
static guint ring_count;
static gchar *frame_title;
static guint16 title_revision = 1;
static guint requested_formats;
static gint64 requested_at;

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
	frame_explicit = TRUE;
	frame_serial = ++serial_counter;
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
	slot->serial = ++serial_counter;
	memcpy(slot->pcm, pcm_data, sizeof (slot->pcm));
	if (!frame_explicit)
	{
		memcpy(frame_pcm, slot->pcm, sizeof (frame_pcm));
		frame_nch = slot->nch;
		frame_length = slot->length;
		frame_valid = TRUE;
		frame_serial = slot->serial;
	}
	G_UNLOCK(frame_lock);
	xmms_trace_stage_waited("vis.capture", start);
}

static gboolean copy_frame_locked(gint time_ms,
				  gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
				  gint *nch, gint *length, guint64 *serial)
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
		if (serial)
			*serial = 0;
		return FALSE;
	}
	if (pcm)
		memcpy(pcm, frame_ring[best].pcm, sizeof (frame_pcm));
	if (nch)
		*nch = frame_ring[best].nch;
	if (length)
		*length = frame_ring[best].length;
	if (serial)
		*serial = frame_ring[best].serial;
	return TRUE;
}

gboolean vis_frame_select(gint time_ms)
{
	gboolean found;
	guint64 serial = 0;

	G_LOCK(frame_lock);
	found = copy_frame_locked(time_ms, frame_pcm, &frame_nch,
				  &frame_length, &serial);
	frame_valid = found;
	frame_explicit = TRUE;
	frame_serial = found ? serial : 0;
	G_UNLOCK(frame_lock);
	return found;
}

gboolean vis_frame_select_copy(gint time_ms,
			       gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
			       gint *nch, gint *length)
{
	gboolean found;

	G_LOCK(frame_lock);
	found = copy_frame_locked(time_ms, pcm, nch, length, NULL);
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
	frame_explicit = FALSE;
	frame_serial = 0;
	frame_nch = 0;
	frame_length = 0;
	ring_start = 0;
	ring_count = 0;
	G_UNLOCK(frame_lock);
	vis_format_clear();
}

gboolean vis_frame_available(void)
{
	gboolean valid;

	G_LOCK(frame_lock);
	valid = frame_valid;
	G_UNLOCK(frame_lock);
	return valid;
}

guint64 vis_frame_selected_serial(void)
{
	guint64 serial = 0;

	G_LOCK(frame_lock);
	if (frame_valid && frame_serial)
		serial = frame_serial;
	G_UNLOCK(frame_lock);
	return serial;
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

static gboolean selected_snapshot(gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
				  gint *nch, guint64 *serial)
{
	gboolean valid;

	G_LOCK(frame_lock);
	valid = frame_valid && frame_serial != 0;
	if (valid)
	{
		memcpy(pcm, frame_pcm, sizeof (frame_pcm));
		*nch = frame_nch;
		*serial = frame_serial;
	}
	G_UNLOCK(frame_lock);
	return valid;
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

	if (!selected_snapshot(frame_copy, &nch, &serial))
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

	G_LOCK(frame_lock);
	found = copy_frame_locked(time_ms, frame_copy, &nch, NULL, &serial);
	G_UNLOCK(frame_lock);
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

	G_LOCK(frame_lock);
	found = copy_frame_locked(time_ms, NULL, NULL, NULL, &due_serial);
	G_UNLOCK(frame_lock);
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

void vis_frame_request_formats(const VisFormatRequest *request)
{
	guint mask = vis_format_mask(request);

	if (!mask)
		return;
	G_LOCK(request_lock);
	requested_formats |= mask;
	requested_at = g_get_monotonic_time();
	G_UNLOCK(request_lock);
}

void vis_frame_prepare_requested(void)
{
	gint16 frame_copy[2][VIS_FRAME_PCM_SAMPLES];
	gint nch = 0;
	guint64 serial = 0;
	gint64 now = g_get_monotonic_time();
	guint mask;

	G_LOCK(request_lock);
	if (requested_formats &&
	    now - requested_at > VIS_FRAME_REQUEST_TTL)
		requested_formats = 0;
	mask = requested_formats;
	G_UNLOCK(request_lock);
	if (!mask)
		return;
	if (!selected_snapshot(frame_copy, &nch, &serial))
		return;
	vis_format_prepare(serial, frame_copy, nch, mask);
}
