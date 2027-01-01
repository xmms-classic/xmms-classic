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

#include <string.h>

#include "libxmms/trace.h"
#include "vis_format.h"
#include "vis_frame.h"

#define VIS_FRAME_REQUEST_TTL (2 * G_USEC_PER_SEC)

G_LOCK_DEFINE_STATIC(frame_lock);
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
static guint ring_order[VIS_FRAME_RING_CAPACITY];
static guint ring_start;
static guint ring_count;
static gint ring_disorder;
static gint inprocess_consumer;
static gint stream_consumer;
static gchar *frame_title;
static guint16 title_revision = 1;
static guint requested_formats;
static gint64 requested_at;
static gint64 (*request_clock)(void) = g_get_monotonic_time;
#ifdef XMMS_VIS_FRAME_TEST_HOOK
guint vis_frame_select_work;
#endif

void vis_frame_set_inprocess_consumer(gboolean active)
{
	g_atomic_int_set(&inprocess_consumer, active ? 1 : 0);
}

void vis_frame_set_stream_clients(gint clients)
{
	g_atomic_int_set(&stream_consumer, clients > 0 ? 1 : 0);
}

void vis_frame_set_request_clock(gint64 (*clock)(void))
{
	request_clock = clock ? clock : g_get_monotonic_time;
}

gboolean vis_frame_capture_active(void)
{
	gboolean active;
	gint64 now = request_clock();

	if (g_atomic_int_get(&inprocess_consumer) ||
	    g_atomic_int_get(&stream_consumer))
		return TRUE;
	G_LOCK(request_lock);
	if (requested_formats &&
	    now - requested_at > VIS_FRAME_REQUEST_TTL)
		requested_formats = 0;
	active = requested_formats != 0;
	G_UNLOCK(request_lock);
	return active;
}

void vis_frame_reset_capture_state(void)
{
	g_atomic_int_set(&inprocess_consumer, 0);
	g_atomic_int_set(&stream_consumer, 0);
	G_LOCK(request_lock);
	requested_formats = 0;
	requested_at = 0;
	G_UNLOCK(request_lock);
}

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

static gint64 push_trace_begin(gint nch)
{
	gchar detail[32];

	if (!xmms_trace_enabled())
		return 0;
	g_snprintf(detail, sizeof (detail), "nch=%d", nch);
	xmms_trace_stage("vis.audio-arrival", detail);
	return g_get_monotonic_time();
}

static gboolean ring_edge_disordered(guint first, guint second)
{
	return frame_ring[first].time_ms > frame_ring[second].time_ms;
}

static void remove_order_locked(guint slot)
{
	guint i;

	for (i = 0; i + 1 < ring_count && ring_order[i] != slot; i++)
		;
	if (i + 1 < ring_count)
		memmove(&ring_order[i], &ring_order[i + 1],
			(ring_count - i - 1) * sizeof (ring_order[0]));
}

static void insert_order_locked(guint slot)
{
	guint n = ring_count - 1, lo = 0, hi = n;

	while (lo < hi)
	{
		guint mid = lo + (hi - lo) / 2;

		if (frame_ring[slot].time_ms <
		    frame_ring[ring_order[mid]].time_ms)
			hi = mid;
		else
			lo = mid + 1;
	}
	memmove(&ring_order[lo + 1], &ring_order[lo],
		(n - lo) * sizeof (ring_order[0]));
	ring_order[lo] = slot;
}

static VisFrameSlot *next_slot_locked(gint time_ms, gint nch, gint length,
				      gint *order_event)
{
	VisFrameSlot *slot;
	guint index, next;
	gboolean was_sorted = ring_disorder == 0;

	if (ring_count == VIS_FRAME_RING_CAPACITY)
	{
		index = ring_start;
		next = (ring_start + 1) % VIS_FRAME_RING_CAPACITY;
		if (ring_count > 1 && ring_edge_disordered(index, next))
			ring_disorder--;
		remove_order_locked(index);
		ring_start = next;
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
	insert_order_locked(index);
	if (ring_count > 1)
	{
		guint last = (ring_start + ring_count - 2) %
			VIS_FRAME_RING_CAPACITY;

		if (ring_edge_disordered(last, index))
			ring_disorder++;
	}
	if (order_event)
		*order_event = was_sorted == (ring_disorder == 0) ? 0 :
			(ring_disorder == 0 ? 1 : -1);
	return slot;
}

static void trace_ring_order(gint order_event)
{
	if (order_event)
		xmms_trace_stage("vis.ring-order", order_event > 0 ?
				 "sorted=1" : "sorted=0");
}

static void publish_slot_locked(const VisFrameSlot *slot)
{
	if (frame_explicit)
		return;
	memcpy(frame_pcm, slot->pcm, sizeof (frame_pcm));
	frame_nch = slot->nch;
	frame_length = slot->length;
	frame_valid = TRUE;
	frame_serial = slot->serial;
}

void vis_frame_capture(const void *pcm_data, gint nch)
{
	gint64 start;

	if (!pcm_data || nch < 1)
		return;
	start = push_trace_begin(nch);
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
	gint64 start;
	gint order_event = 0;

	if (!pcm_data || nch < 1)
		return;
	start = push_trace_begin(nch);
	G_LOCK(frame_lock);
	slot = next_slot_locked(time_ms, nch, length, &order_event);
	memcpy(slot->pcm, pcm_data, sizeof (slot->pcm));
	publish_slot_locked(slot);
	G_UNLOCK(frame_lock);
	trace_ring_order(order_event);
	xmms_trace_stage_waited("vis.capture", start);
}

void vis_frame_push_interleaved(gint time_ms, const gint16 *pcm_data,
				gint nch, gint frames)
{
	VisFrameSlot *slot;
	gint length;
	gint i;
	gint64 start;
	gint order_event = 0;

	if (!pcm_data || nch < 1 || nch > 2)
		return;
	start = push_trace_begin(nch);
	length = CLAMP(frames, 0, VIS_FRAME_PCM_SAMPLES);
	G_LOCK(frame_lock);
	slot = next_slot_locked(time_ms, nch, length, &order_event);
	if (nch == 1)
	{
		memcpy(slot->pcm[0], pcm_data, length * sizeof (gint16));
		memset(slot->pcm[1], 0, sizeof (slot->pcm[1]));
	}
	else
	{
		for (i = 0; i < length; i++)
		{
			slot->pcm[0][i] = pcm_data[i * 2];
			slot->pcm[1][i] = pcm_data[i * 2 + 1];
		}
		if (length < VIS_FRAME_PCM_SAMPLES)
			memset(slot->pcm[1] + length, 0,
			       (VIS_FRAME_PCM_SAMPLES - length) *
			       sizeof (gint16));
	}
	if (length < VIS_FRAME_PCM_SAMPLES)
		memset(slot->pcm[0] + length, 0,
		       (VIS_FRAME_PCM_SAMPLES - length) * sizeof (gint16));
	publish_slot_locked(slot);
	G_UNLOCK(frame_lock);
	trace_ring_order(order_event);
	xmms_trace_stage_waited("vis.capture", start);
}

static gint find_due_locked(gint time_ms)
{
	guint lo = 0, hi = ring_count;

	while (lo < hi)
	{
		guint mid = lo + (hi - lo) / 2;
		guint slot = ring_order[mid];

#ifdef XMMS_VIS_FRAME_TEST_HOOK
		vis_frame_select_work++;
#endif
		if (frame_ring[slot].time_ms <= time_ms)
			lo = mid + 1;
		else
			hi = mid;
	}
	if (!lo)
		return -1;
	return (gint) ring_order[lo - 1];
}

static gboolean copy_frame_locked(gint time_ms,
				  gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
				  gint *nch, gint *length, guint64 *serial)
{
	gint best = find_due_locked(time_ms);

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
	ring_disorder = 0;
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

gboolean vis_frame_selected_snapshot(gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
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

gboolean vis_frame_due_frame(gint time_ms,
			     gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
			     gint *nch, guint64 *serial)
{
	gboolean found;

	G_LOCK(frame_lock);
	found = copy_frame_locked(time_ms, pcm, nch, NULL, serial);
	G_UNLOCK(frame_lock);
	return found;
}

void vis_frame_request_formats(const VisFormatRequest *request)
{
	guint mask = vis_format_mask(request);

	if (!mask)
		return;
	G_LOCK(request_lock);
	requested_formats |= mask;
	requested_at = request_clock();
	G_UNLOCK(request_lock);
}

void vis_frame_prepare_requested(void)
{
	gint16 frame_copy[2][VIS_FRAME_PCM_SAMPLES];
	gint nch = 0;
	guint64 serial = 0;
	gint64 now = request_clock();
	guint mask;

	G_LOCK(request_lock);
	if (requested_formats &&
	    now - requested_at > VIS_FRAME_REQUEST_TTL)
		requested_formats = 0;
	mask = requested_formats;
	G_UNLOCK(request_lock);
	if (!mask)
		return;
	if (!vis_frame_selected_snapshot(frame_copy, &nch, &serial))
		return;
	vis_format_prepare(serial, frame_copy, nch, mask);
}
