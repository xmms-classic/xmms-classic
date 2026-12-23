#ifndef XMMS_PLAYBACK_CAPTURE_H
#define XMMS_PLAYBACK_CAPTURE_H

#include "input-harness.h"

typedef struct
{
	OutputPlugin original;
	InputCapture *capture;
	guint written_bytes;
	int flush_time;
	gint capacity;
	gint polls;
	gint flushed;
	gboolean draining;
	gint delay_ms;
	gboolean drain_clock;
	gint drain_step_ms;
	gint drain_time_ms;
	gint bytes_per_ms;
} PlaybackCapture;

void playback_capture_install(PlaybackCapture *state, InputPlugin *plugin,
			      InputCapture *capture);
void playback_capture_restore(PlaybackCapture *state, InputPlugin *plugin);
void playback_capture_reset(PlaybackCapture *state, gint capacity,
			    gint flush_time_ms);
void playback_capture_start_drain_clock(PlaybackCapture *state,
					gint capacity_bytes,
					gint step_ms);
void playback_capture_set_delay(PlaybackCapture *state, gint delay_ms);
void playback_capture_wait(gint *value, gint target, const char *event);

#endif
