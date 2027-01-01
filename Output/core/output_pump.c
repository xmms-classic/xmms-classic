/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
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
#include "output_core_internal.h"

#define BUSY_LIMIT 500

/* Keep the write recheck private to this transfer. Position queries
 * must always sample the device themselves. */
int output_core_write_busy(output_core *core, int used)
{
	pthread_mutex_lock(&core->state_lock);
	core->busy_recheck = used;
	pthread_mutex_unlock(&core->state_lock);
	return OUTPUT_CORE_WRITE_BUSY;
}

static void observe_busy_depth_locked(output_core *core, int used)
{
	if (used >= 0 && (core->busy_used < 0 || used < core->busy_used))
	{
		if (core->busy_used >= 0)
			core->busy_count = 0;
		core->busy_used = used;
	}
}

static void handle_busy(output_core *core)
{
	int used = core->ops->device_buffer_used ?
		core->ops->device_buffer_used(core->ctx) : -1;
	gboolean stalled;

	pthread_mutex_lock(&core->state_lock);
	core->transfer_pending = FALSE;
	if (!core->busy_count)
		core->busy_used = -1;
	observe_busy_depth_locked(core, core->busy_recheck);
	observe_busy_depth_locked(core, used);
	stalled = ++core->busy_count >= BUSY_LIMIT && core->flush == -1;
	pthread_mutex_unlock(&core->state_lock);
	if (stalled && output_core_is_going(core))
		output_core_fail(core);
}

static gboolean read_chunk(output_core *core, int budget)
{
	gboolean wrote = FALSE;
	int span, written;

	while (budget > 0 && output_core_is_going(core))
	{
		int rd;

		pthread_mutex_lock(&core->state_lock);
		rd = core->rd_index;
		span = MIN(budget, core->buffer_size - rd);
		core->busy_recheck = -1;
		core->transfer_pending = TRUE;
		pthread_mutex_unlock(&core->state_lock);

		written = core->ops->write_chunk(core->ctx,
						 core->buffer + rd, span);
		if (written == OUTPUT_CORE_WRITE_BUSY)
		{
			handle_busy(core);
			break;
		}
		if (written <= 0)
		{
			output_core_fail(core);
			pthread_mutex_lock(&core->state_lock);
			core->transfer_pending = FALSE;
			pthread_mutex_unlock(&core->state_lock);
			break;
		}

		pthread_mutex_lock(&core->state_lock);
		core->busy_count = 0;
		core->rd_index = (rd + written) % core->buffer_size;
		core->output_bytes += (guint64) written;
		core->transfer_pending = FALSE;
		pthread_mutex_unlock(&core->state_lock);
		budget -= written;
		wrote = TRUE;
		if (written < span)
			break;
	}

	if (wrote)
		output_core_notify(core);
	return wrote;
}

gboolean output_core_pump_once(output_core *core)
{
	gboolean progress = FALSE;
	gboolean ready;
	gboolean ring_empty;
	int flush_time = 0;
	gboolean reset_ring = FALSE;
	gboolean reset_prebuffer = FALSE;
	gboolean has_flush = FALSE;
	guint64 flush_written = 0;

	output_core_wake_drain(core);
	if (!output_core_is_going(core))
		return FALSE;
	pthread_mutex_lock(&core->state_lock);
	if (output_core_ring_used_locked(core) > core->prebuffer_size)
		core->prebuffer = FALSE;
	if (core->flush != -1)
	{
		has_flush = TRUE;
		flush_time = core->flush;
		reset_ring = core->flush_reset_ring;
		reset_prebuffer = core->flush_reset_prebuffer;
		flush_written = (guint64) flush_time *
			core->input.bps / 1000;
	}
	pthread_mutex_unlock(&core->state_lock);

	if (output_core_pause_tick(core))
	{
		pthread_mutex_lock(&core->state_lock);
		core->busy_count = 0;
		pthread_mutex_unlock(&core->state_lock);
		progress = TRUE;
	}

	if (has_flush)
	{
		output_core_flush_apply(core, flush_time, flush_written,
					reset_ring, reset_prebuffer);
		progress = TRUE;
	}

	pthread_mutex_lock(&core->state_lock);
	ready = output_core_ring_used_locked(core) > 0 &&
		!core->prebuffer;
	pthread_mutex_unlock(&core->state_lock);

	if (ready && !output_core_is_paused(core) && core->ops->write_chunk &&
	    output_core_is_going(core))
	{
		if (!core->ops->wait_writable ||
		    (output_core_is_going(core) &&
		     core->ops->wait_writable(core->ctx,
					      OUTPUT_CORE_WAIT_FOREVER)))
		{
			int budget;

			pthread_mutex_lock(&core->state_lock);
			budget = MIN(core->chunk_size,
				     output_core_ring_used_locked(core));
			pthread_mutex_unlock(&core->state_lock);
			if (read_chunk(core, budget))
				progress = TRUE;

			pthread_mutex_lock(&core->state_lock);
			ring_empty = output_core_ring_used_locked(core) == 0;
			if (ring_empty)
				pthread_cond_broadcast(&core->state_cond);
			pthread_mutex_unlock(&core->state_lock);
			if (ring_empty && core->ops->after_drain)
				core->ops->after_drain(core->ctx);
		}
	}

	return progress;
}

void *output_core_loop(void *arg)
{
	output_core *core = arg;

#ifdef __linux__
	pthread_setname_np(pthread_self(), "output-core");
#endif
	while (output_core_is_going(core))
	{
		if (output_core_pump_once(core))
			continue;
		if (!output_core_is_going(core))
			break;
		output_core_wait_event(core, output_core_retry_pending(core) ?
				       PUMP_WAIT_US : OUTPUT_CORE_WAIT_FOREVER);
	}

	return NULL;
}

int output_core_ring_used(output_core *core)
{
	int used;

	pthread_mutex_lock(&core->state_lock);
	used = output_core_ring_used_locked(core);
	pthread_mutex_unlock(&core->state_lock);
	return used;
}

int output_core_used(output_core *core)
{
	if (core->realtime)
		return 0;
	return output_core_ring_used(core);
}

int output_core_free(output_core *core)
{
	int free_bytes;
	gboolean released = FALSE;

	if (core->realtime)
		return output_core_is_paused(core) ? 0 : 1000000;

	pthread_mutex_lock(&core->state_lock);
	if (core->remove_prebuffer && core->prebuffer)
	{
		core->prebuffer = FALSE;
		core->remove_prebuffer = FALSE;
		released = TRUE;
	}
	if (core->prebuffer)
		core->remove_prebuffer = TRUE;

	if (core->rd_index > core->wr_index)
		free_bytes = (core->rd_index - core->wr_index) -
			core->reserve - 1;
	else
		free_bytes = (core->buffer_size -
			      (core->wr_index - core->rd_index)) -
			core->reserve - 1;
	pthread_mutex_unlock(&core->state_lock);
	if (released)
		output_core_wake(core);
	return free_bytes;
}

/* A gone-for-good device with nothing outstanding lost the queued audio:
 * publish failure; outstanding audio keeps the frozen estimate. */
static gboolean output_core_device_gone(output_core *core, int device_used)
{
	gboolean outstanding;

	if (device_used != OUTPUT_CORE_DEVICE_GONE)
		return FALSE;
	pthread_mutex_lock(&core->state_lock);
	outstanding = core->transfer_pending ||
		output_core_ring_used_locked(core) > 0;
	pthread_mutex_unlock(&core->state_lock);
	if (outstanding || !output_core_is_going(core))
		return FALSE;
	output_core_fail(core);
	return TRUE;
}

/* Completion is honest: only a going, unpaused core with an empty ring
 * and a positively empty device is drained; unknown keeps playing. */
int output_core_playing(output_core *core)
{
	int ring_used;
	int device_used = 0;

	if (!output_core_is_going(core))
		return 0;
	if (output_core_unpause_pending(core))
		return TRUE;
	if (output_core_is_paused(core))
		return TRUE;
	pthread_mutex_lock(&core->state_lock);
	ring_used = output_core_ring_used_locked(core);
	pthread_mutex_unlock(&core->state_lock);
	if (core->ops->device_buffer_used)
	{
		device_used = core->ops->device_buffer_used(core->ctx);
		if (output_core_device_gone(core, device_used))
			return FALSE;
	}
	if (ring_used > 0 || device_used != 0)
		return TRUE;

	return FALSE;
}

#define OUTPUT_TIME_ATTEMPTS 8
#define OUTPUT_TIME_RETRY_US 500

static int output_core_written_time_locked(output_core *core)
{
	if (core->written_bps <= 0)
		return 0;
	return (int) (core->written * 1000 / core->written_bps);
}

static int output_core_clamp_time_locked(output_core *core, int time)
{
	int written_time = output_core_written_time_locked(core);

	if (written_time > 0 && time >= written_time)
		return written_time - 1;
	return time;
}

/* Publishes the played position; while the ring or device holds audio,
 * a position at or past the written time is pulled back to written - 1. */
static int output_core_accept_time(output_core *core, guint64 output_bytes,
				   guint64 device_used)
{
	guint64 played = output_bytes >= device_used ?
		output_bytes - device_used : 0;
	int time = core->output_time_offset;

	if (core->output.bps > 0)
		time += (int) (played * 1000 / core->output.bps);
	if (output_core_ring_used_locked(core) > 0 || device_used > 0)
		time = output_core_clamp_time_locked(core, time);
	core->published_time = time;
	return time;
}

/* The exhausted-retry fallback keeps the accepted-sample invariant: a
 * rejected or unknown sample cannot establish device emptiness, so the
 * stored position stays below the written clock; a validated sample is
 * accepted in the loop instead, unclamped once nothing is queued. */
static int output_core_stored_time(output_core *core)
{
	int time;

	pthread_mutex_lock(&core->state_lock);
	if (g_atomic_int_get(&core->status) == OUTPUT_CORE_FAILED)
	{
		pthread_mutex_unlock(&core->state_lock);
		return -2;
	}
	time = output_core_clamp_time_locked(core, core->published_time);
	core->published_time = time;
	pthread_mutex_unlock(&core->state_lock);
	return time;
}

/* Pairs the submitted byte count with the device delay. Sinks without a
 * delay callback take one snapshot under the state lock: the worker
 * publishes the counters together, so the snapshot is coherent even with
 * a transfer in flight, and the query never waits behind a blocked write.
 * Device-backed outputs sample the delay outside the lock and revalidate
 * the submitted bytes and transfer flag, retrying a bounded number of
 * times; a gone-for-good device or failure during the query answers -2,
 * and the exhausted or unusable query falls back to the stored position. */
int output_core_output_time(output_core *core)
{
	int device_used = 0;
	int time = 0;
	int attempt;

	if (!output_core_is_going(core))
		return output_core_failed(core) ? -2 : 0;

	if (core->ops->device_buffer_used == NULL)
	{
		pthread_mutex_lock(&core->state_lock);
		if (g_atomic_int_get(&core->status) == OUTPUT_CORE_FAILED)
		{
			pthread_mutex_unlock(&core->state_lock);
			return -2;
		}
		time = output_core_accept_time(core, core->output_bytes, 0);
		pthread_mutex_unlock(&core->state_lock);
		return time;
	}

	for (attempt = 0; attempt < OUTPUT_TIME_ATTEMPTS; attempt++)
	{
		gboolean coherent = FALSE;
		guint64 bytes;

		pthread_mutex_lock(&core->state_lock);
		if (g_atomic_int_get(&core->status) == OUTPUT_CORE_FAILED)
		{
			pthread_mutex_unlock(&core->state_lock);
			return -2;
		}
		bytes = core->output_bytes;
		pthread_mutex_unlock(&core->state_lock);

		device_used = core->ops->device_buffer_used(core->ctx);
		if (output_core_device_gone(core, device_used))
			return -2;
		if (device_used >= 0)
		{
			pthread_mutex_lock(&core->state_lock);
			coherent = !core->transfer_pending &&
				core->output_bytes == bytes;
			if (coherent)
			{
				if (g_atomic_int_get(&core->status) ==
				    OUTPUT_CORE_FAILED)
				{
					pthread_mutex_unlock(&core->state_lock);
					return -2;
				}
				time = output_core_accept_time(core, bytes,
							       (guint64) device_used);
				pthread_mutex_unlock(&core->state_lock);
				return time;
			}
			pthread_mutex_unlock(&core->state_lock);
		}
		if (attempt + 1 < OUTPUT_TIME_ATTEMPTS)
			g_usleep(OUTPUT_TIME_RETRY_US);
	}

	return output_core_stored_time(core);
}

int output_core_written_time(output_core *core)
{
	guint64 written;
	int bps;

	if (!output_core_is_going(core))
		return 0;
	pthread_mutex_lock(&core->state_lock);
	written = core->written;
	bps = core->written_bps;
	pthread_mutex_unlock(&core->state_lock);
	if (bps <= 0)
		return 0;
	return (written * 1000) / bps;
}

int output_core_output_time_offset(output_core *core)
{
	int offset;

	pthread_mutex_lock(&core->state_lock);
	offset = core->output_time_offset;
	pthread_mutex_unlock(&core->state_lock);
	return offset;
}

guint64 output_core_output_bytes(output_core *core)
{
	guint64 bytes;

	pthread_mutex_lock(&core->state_lock);
	bytes = core->output_bytes;
	pthread_mutex_unlock(&core->state_lock);
	return bytes;
}
