/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef CHRISTMAS_TREE_AUDIO_ANALYSIS_H
#define CHRISTMAS_TREE_AUDIO_ANALYSIS_H

#include <glib.h>

#define CHRISTMAS_AUDIO_BINS 256u
#define CHRISTMAS_METER_BANDS 16
#define CHRISTMAS_BASS_START_BIN 0u
#define CHRISTMAS_BASS_END_BIN 8u
#define CHRISTMAS_MID_START_BIN 8u
#define CHRISTMAS_MID_END_BIN 64u
#define CHRISTMAS_TREBLE_START_BIN 64u
#define CHRISTMAS_TREBLE_END_BIN 256u

typedef struct
{
	gfloat bass;
	gfloat mid;
	gfloat treble;
	gfloat onset;
	gfloat beat;
	gfloat energy;
	gfloat star_pulse;
	gfloat light_twinkle;
	gfloat beat_surge;
	gfloat idle_mix;
	gdouble time;
	gfloat meters[CHRISTMAS_METER_BANDS];
	guint beat_count;
	gboolean idle;
	gfloat previous_weighted;
	gfloat flux_average;
	gfloat beat_cooldown;
} ChristmasAudioAnalysis;

void christmas_audio_analysis_init(ChristmasAudioAnalysis *analysis);
void christmas_audio_analysis_update(ChristmasAudioAnalysis *analysis,
				     const gint16 *freq_bins,
				     guint bin_count,
				     gboolean frame_valid,
				     gdouble delta_seconds);
void christmas_audio_analysis_advance(ChristmasAudioAnalysis *analysis,
				      gdouble delta_seconds);

#endif
