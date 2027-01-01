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
#include <string.h>

#include "output_core_internal.h"

void (*output_core_fail_probe)(void);
void (*output_core_stop_probe)(void);

static gboolean format_equal(const OutputCoreFormat *a,
			     const OutputCoreFormat *b)
{
	return a->platform_tag == b->platform_tag &&
		a->frequency == b->frequency &&
		a->channels == b->channels &&
		a->bps == b->bps &&
		a->kind == b->kind &&
		a->native_endian == b->native_endian;
}

output_core *output_core_new(const OutputCoreOps *ops, void *ctx)
{
	output_core *core;

	core = g_malloc0(sizeof(*core));
	pthread_mutex_init(&core->state_lock, NULL);
	pthread_mutex_init(&core->pause_lock, NULL);
	core->ops = ops;
	core->ctx = ctx;
	core->flush = -1;

	return core;
}

void output_core_destroy(output_core *core)
{
	if (!core)
		return;

	g_free(core->buffer);
	pthread_mutex_destroy(&core->state_lock);
	pthread_mutex_destroy(&core->pause_lock);
	g_free(core);
}

void output_core_set_effects(output_core *core,
			     const OutputCoreEffectOps *effects, void *ctx)
{
	core->effects = effects;
	core->effect_ctx = ctx;
}

void output_core_set_formats(output_core *core,
			     const OutputCoreFormat *input,
			     const OutputCoreFormat *effect,
			     const OutputCoreFormat *output)
{
	pthread_mutex_lock(&core->state_lock);
	core->input = *input;
	core->effect = *effect;
	core->output = *output;
	core->written_bps = effect->bps;
	pthread_mutex_unlock(&core->state_lock);
}

void output_core_set_written_bps(output_core *core, int bps)
{
	pthread_mutex_lock(&core->state_lock);
	core->written_bps = bps;
	pthread_mutex_unlock(&core->state_lock);
}

void output_core_format_set(OutputCoreFormat *fmt, int platform_tag,
			    int frequency, int channels, int bps,
			    OutputSampleKind kind, gboolean native_endian)
{
	fmt->platform_tag = platform_tag;
	fmt->frequency = frequency;
	fmt->channels = channels;
	fmt->bps = bps;
	fmt->kind = kind;
	fmt->native_endian = native_endian;
}

gboolean output_core_start(output_core *core, int buffer_size,
			   int prebuffer_size, int reserve, int chunk_size,
			   gboolean realtime, gboolean start_thread)
{
	g_free(core->buffer);

	pthread_mutex_lock(&core->state_lock);
	core->buffer_size = buffer_size;
	core->prebuffer_size = prebuffer_size;
	core->reserve = reserve;
	core->chunk_size = chunk_size;
	core->realtime = realtime;
	core->buffer = g_malloc0(buffer_size);
	core->rd_index = 0;
	core->wr_index = 0;
	core->output_time_offset = 0;
	core->published_time = 0;
	core->written = 0;
	core->output_bytes = 0;
	core->busy_count = 0;
	core->prebuffer = TRUE;
	core->remove_prebuffer = FALSE;
	core->flush = -1;
	core->thread_started = FALSE;
	pthread_mutex_unlock(&core->state_lock);
	g_atomic_int_set(&core->status, OUTPUT_CORE_GOING);
	pthread_mutex_lock(&core->pause_lock);
	core->paused = FALSE;
	core->do_pause = FALSE;
	core->unpause = FALSE;
	pthread_mutex_unlock(&core->pause_lock);

	if (start_thread && !realtime)
	{
		if (pthread_create(&core->thread, NULL, output_core_loop,
				   core) != 0)
		{
			g_atomic_int_set(&core->status, OUTPUT_CORE_STOPPED);
			return FALSE;
		}
		pthread_mutex_lock(&core->state_lock);
		core->thread_started = TRUE;
		pthread_mutex_unlock(&core->state_lock);
	}

	return TRUE;
}

void output_core_stop(output_core *core)
{
	if (!core)
		return;

	if (!output_core_failed(core) && output_core_stop_probe)
		output_core_stop_probe();
	g_atomic_int_compare_and_exchange(&core->status,
					  OUTPUT_CORE_GOING,
					  OUTPUT_CORE_STOPPED);
	pthread_mutex_lock(&core->state_lock);
	gboolean started = core->thread_started;
	pthread_mutex_unlock(&core->state_lock);
	if (started)
	{
		pthread_join(core->thread, NULL);
		pthread_mutex_lock(&core->state_lock);
		core->thread_started = FALSE;
		pthread_mutex_unlock(&core->state_lock);
	}
	if (core->ops->close_device)
		core->ops->close_device(core->ctx);
	pthread_mutex_lock(&core->state_lock);
	core->rd_index = 0;
	core->wr_index = 0;
	core->flush = -1;
	pthread_mutex_unlock(&core->state_lock);
}

gboolean output_core_drain(output_core *core)
{
	if (!core)
		return FALSE;

	pthread_mutex_lock(&core->state_lock);
	core->prebuffer = FALSE;
	core->remove_prebuffer = FALSE;
	gboolean started = core->thread_started;
	pthread_mutex_unlock(&core->state_lock);

	if (!started)
	{
		while (output_core_ring_used(core) > 0 &&
		       output_core_is_going(core))
			if (!output_core_pump_once(core) && output_core_is_going(core))
				g_usleep(PUMP_WAIT_US);
	}
	else
	{
		while (output_core_ring_used(core) > 0 &&
		       output_core_is_going(core))
			g_usleep(1000);
	}

	return output_core_ring_used(core) == 0;
}

int output_core_is_going(output_core *core)
{
	return core && g_atomic_int_get(&core->status) == OUTPUT_CORE_GOING;
}

gboolean output_core_failed(output_core *core)
{
	return core && g_atomic_int_get(&core->status) == OUTPUT_CORE_FAILED;
}

void output_core_fail(output_core *core)
{
	if (!core)
		return;
	g_atomic_int_set(&core->status, OUTPUT_CORE_FAILED);
	if (output_core_fail_probe)
		output_core_fail_probe();
	pthread_mutex_lock(&core->state_lock);
	core->flush = -1;
	pthread_mutex_unlock(&core->state_lock);
}

void output_core_ring_write(output_core *core, const void *data, int len)
{
	const char *src = data;
	int cnt, off = 0;

	pthread_mutex_lock(&core->state_lock);
	while (len > 0)
	{
		cnt = MIN(len, core->buffer_size - core->wr_index);
		memcpy(core->buffer + core->wr_index, src + off, cnt);
		core->wr_index = (core->wr_index + cnt) % core->buffer_size;
		len -= cnt;
		off += cnt;
	}
	pthread_mutex_unlock(&core->state_lock);
}

gboolean output_core_write(output_core *core, const void *data, int len)
{
	gpointer buf = (gpointer) data;
	int out_len = len;

	if (!core || !output_core_is_going(core) || len <= 0)
		return FALSE;

	pthread_mutex_lock(&core->state_lock);
	core->remove_prebuffer = FALSE;
	pthread_mutex_unlock(&core->state_lock);

	if (core->effects)
	{
		if (core->effects->get_format)
		{
			OutputCoreFormat effect;
			gboolean changed;

			pthread_mutex_lock(&core->state_lock);
			effect = core->effect;
			pthread_mutex_unlock(&core->state_lock);
			core->effects->get_format(core->effect_ctx, &effect);
			pthread_mutex_lock(&core->state_lock);
			changed = !format_equal(&effect, &core->effect);
			if (changed)
				core->effect = effect;
			pthread_mutex_unlock(&core->state_lock);
			if (changed && core->ops->reopen &&
			    !core->ops->reopen(core->ctx))
			{
				output_core_fail(core);
				return FALSE;
			}
		}
		if (core->effects->process)
		{
			out_len = core->effects->process(core->effect_ctx,
							 &buf, len);
			if (out_len < 0)
				return FALSE;
			if (out_len == 0)
			{
				pthread_mutex_lock(&core->state_lock);
				core->written += len;
				pthread_mutex_unlock(&core->state_lock);
				return TRUE;
			}
		}
	}

	pthread_mutex_lock(&core->state_lock);
	core->written += len;
	pthread_mutex_unlock(&core->state_lock);

	if (core->realtime)
	{
		if (output_core_is_paused(core))
			return TRUE;
		if (core->ops->write_chunk)
		{
			int written;

			pthread_mutex_lock(&core->state_lock);
			core->transfer_pending = TRUE;
			pthread_mutex_unlock(&core->state_lock);
			written = core->ops->write_chunk(core->ctx, buf,
							 out_len);
			pthread_mutex_lock(&core->state_lock);
			if (written > 0)
				core->output_bytes += (guint64) written;
			core->transfer_pending = FALSE;
			pthread_mutex_unlock(&core->state_lock);
		}
		return TRUE;
	}

	output_core_ring_write(core, buf, out_len);
	return TRUE;
}

void output_core_note_format_change(output_core *core)
{
	pthread_mutex_lock(&core->state_lock);
	if (core->output.bps)
		core->output_time_offset +=
			(core->output_bytes * 1000) / core->output.bps;
	core->output_bytes = 0;
	core->busy_count = 0;
	pthread_mutex_unlock(&core->state_lock);
}

void output_core_pause(output_core *core, short p)
{
	pthread_mutex_lock(&core->pause_lock);
	if (!core->realtime)
	{
		if (p == TRUE)
			core->do_pause = TRUE;
		else
			core->unpause = TRUE;
	}
	else
		core->paused = p;
	pthread_mutex_unlock(&core->pause_lock);
}

gboolean output_core_pause_tick(output_core *core)
{
	gboolean do_pause = FALSE;
	gboolean unpause = FALSE;

	pthread_mutex_lock(&core->pause_lock);
	if (core->do_pause && !core->paused)
	{
		core->do_pause = FALSE;
		core->paused = TRUE;
		do_pause = TRUE;
	}
	else if (core->unpause && core->paused)
		unpause = TRUE;
	pthread_mutex_unlock(&core->pause_lock);

	if (do_pause)
	{
		if (core->ops->pause_begin)
			core->ops->pause_begin(core->ctx);
		return TRUE;
	}
	if (unpause)
	{
		if (core->ops->unpause)
			core->ops->unpause(core->ctx);
		pthread_mutex_lock(&core->pause_lock);
		core->paused = FALSE;
		core->unpause = FALSE;
		pthread_mutex_unlock(&core->pause_lock);
		return TRUE;
	}

	return FALSE;
}

gboolean output_core_unpause_pending(output_core *core)
{
	gboolean pending;

	if (!core)
		return FALSE;
	pthread_mutex_lock(&core->pause_lock);
	pending = core->paused && core->unpause;
	pthread_mutex_unlock(&core->pause_lock);
	return pending;
}

void output_core_flush_apply(output_core *core, int time, guint64 written,
			     gboolean reset_ring, gboolean reset_prebuffer)
{
	if (core->ops->flush_begin)
		core->ops->flush_begin(core->ctx);

	pthread_mutex_lock(&core->state_lock);
	core->output_time_offset = time;
	core->published_time = time;
	core->written = written;
	core->output_bytes = 0;
	core->busy_count = 0;
	if (reset_ring)
		core->rd_index = core->wr_index = 0;
	if (reset_prebuffer)
		core->prebuffer = TRUE;
	core->flush = -1;
	pthread_mutex_unlock(&core->state_lock);
}

void output_core_flush(output_core *core, int time, gboolean defer,
		       gboolean reset_ring, gboolean reset_prebuffer)
{
	guint64 written;

	if (defer && output_core_is_going(core))
	{
		gboolean posted = FALSE;
		gboolean started;

		pthread_mutex_lock(&core->state_lock);
		if (output_core_is_going(core))
		{
			core->flush = time;
			core->flush_reset_ring = reset_ring;
			core->flush_reset_prebuffer = reset_prebuffer;
			posted = TRUE;
		}
		pthread_mutex_unlock(&core->state_lock);
		if (posted)
		{
			for (;;)
			{
				gboolean pending;
				gboolean running;

				pthread_mutex_lock(&core->state_lock);
				started = core->thread_started;
				pending = core->flush != -1;
				running = output_core_is_going(core);
				pthread_mutex_unlock(&core->state_lock);
				if (!started || !pending || !running)
					return;
				g_usleep(1000);
			}
		}
	}

	pthread_mutex_lock(&core->state_lock);
	written = (guint64) time * core->input.bps / 1000;
	pthread_mutex_unlock(&core->state_lock);
	output_core_flush_apply(core, time, written,
				reset_ring, reset_prebuffer);
}

gboolean output_core_flush_pending(output_core *core)
{
	gboolean pending;

	pthread_mutex_lock(&core->state_lock);
	pending = core->flush != -1;
	pthread_mutex_unlock(&core->state_lock);
	return pending;
}

void output_core_set_prebuffer(output_core *core, gboolean prebuffer)
{
	pthread_mutex_lock(&core->state_lock);
	core->prebuffer = prebuffer;
	pthread_mutex_unlock(&core->state_lock);
}

gboolean output_core_is_prebuffering(output_core *core)
{
	gboolean prebuffer;

	pthread_mutex_lock(&core->state_lock);
	prebuffer = core->prebuffer;
	pthread_mutex_unlock(&core->state_lock);
	return prebuffer;
}

gboolean output_core_is_paused(output_core *core)
{
	gboolean paused;

	pthread_mutex_lock(&core->pause_lock);
	paused = core->paused;
	pthread_mutex_unlock(&core->pause_lock);
	return paused;
}
