#include <stdlib.h>
#include "playback-capture.h"

static PlaybackCapture *active;

static int buffer_playing(void)
{
	if (active->drain_clock)
	{
		gint written = active->original.written_time();

		if (active->drain_time_ms < written)
			active->drain_time_ms = MIN(active->drain_time_ms +
						    active->drain_step_ms,
						    written);
		return active->drain_time_ms < written;
	}
	active->draining = TRUE;
	return TRUE;
}

static int buffer_free(void)
{
	g_atomic_int_inc(&active->polls);
	return g_atomic_int_get(&active->capacity);
}

static void check_write(void *data, int size)
{
	int available = g_atomic_int_get(&active->capacity);

	g_assert_cmpint(size, <=, available);
	g_assert_false(active->capture->paused);
	g_assert_cmpint(size % (2 * active->capture->channels), ==, 0);
	g_assert_cmpuint(active->capture->vis->len, ==,
			 active->capture->pcm->len + size);
	g_assert_cmpint(active->capture->vis_time, ==,
			active->original.written_time());
	active->written_bytes += size;
	active->original.write_audio(data, size);
}

static void capture_flush(int time)
{
	active->original.flush(time);
	g_atomic_int_set(&active->flushed, time == active->flush_time);
}

static int capture_output_time(void)
{
	int time = active->drain_clock ? active->drain_time_ms :
		active->original.output_time();

	if (active->delay_ms > 0 && active->draining)
		time = MAX(time - active->delay_ms, 0);
	return time;
}

void playback_capture_install(PlaybackCapture *state, InputPlugin *plugin,
			      InputCapture *capture)
{
	active = state;
	state->capture = capture;
	state->original = *plugin->output;
	state->written_bytes = 0;
	state->flush_time = 1000;
	plugin->output->buffer_playing = buffer_playing;
	plugin->output->buffer_free = buffer_free;
	plugin->output->write_audio = check_write;
	plugin->output->output_time = capture_output_time;
	plugin->output->flush = capture_flush;
}

void playback_capture_restore(PlaybackCapture *state, InputPlugin *plugin)
{
	if (state->original.buffer_playing)
		plugin->output->buffer_playing = state->original.buffer_playing;
	*plugin->output = state->original;
	if (active == state)
		active = NULL;
}

void playback_capture_reset(PlaybackCapture *state, gint capacity,
			    gint flush_time_ms)
{
	state->capacity = capacity;
	state->polls = 0;
	state->flushed = 0;
	state->draining = FALSE;
	state->flush_time = flush_time_ms;
	state->delay_ms = 0;
	state->drain_clock = FALSE;
	state->drain_step_ms = 0;
	state->drain_time_ms = 0;
	state->bytes_per_ms = 0;
}

void playback_capture_start_drain_clock(PlaybackCapture *state,
					gint capacity_bytes,
					gint step_ms)
{
	state->capacity = capacity_bytes;
	state->polls = 0;
	state->flushed = 0;
	state->draining = FALSE;
	state->drain_clock = TRUE;
	state->drain_step_ms = step_ms > 0 ? step_ms : 1;
	state->drain_time_ms = 0;
}

void playback_capture_set_delay(PlaybackCapture *state, gint delay_ms)
{
	state->delay_ms = delay_ms;
}

void playback_capture_wait(gint *value, gint target, const char *event)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (g_atomic_int_get(value) < target)
	{
		if (g_get_monotonic_time() >= deadline)
			g_error("Timed out waiting for %s", event);
		g_usleep(1000);
	}
}
