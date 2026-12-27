/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "audio_analysis.h"

#include <math.h>
#include <string.h>

#define MAX_STEP_SECONDS 0.25f
#define SILENCE_LEVEL 0.015f

static gfloat clamp01(gfloat value)
{
	if (value < 0.0f)
		return 0.0f;
	if (value > 1.0f)
		return 1.0f;
	return value;
}

static gfloat smooth_to(gfloat current, gfloat target, gfloat dt,
			gfloat attack_tau, gfloat release_tau)
{
	gfloat tau;

	if (dt <= 0.0f)
		return current;
	tau = target > current ? attack_tau : release_tau;
	return current + (target - current) * (1.0f - expf(-dt / tau));
}

static gfloat band_level(const gint16 *freq, guint bin_count, guint start,
			 guint end)
{
	guint i;
	guint count;
	gdouble sum = 0.0;
	gdouble peak = 0.0;
	gdouble rms;
	gdouble combined;

	if (!freq || start >= bin_count || start >= end)
		return 0.0f;
	end = MIN(end, bin_count);
	count = end - start;
	for (i = start; i < end; i++)
	{
		gdouble value = fabs((gdouble) freq[i]) / 32768.0;

		if (value > peak)
			peak = value;
		sum += value * value;
	}
	rms = sqrt(sum / (gdouble) count);
	combined = 0.65 * rms + 0.35 * peak;
	return (gfloat) CLAMP(sqrt(combined) * 1.45, 0.0, 1.0);
}

void christmas_audio_analysis_init(ChristmasAudioAnalysis *analysis)
{
	if (!analysis)
		return;
	memset(analysis, 0, sizeof (*analysis));
	analysis->idle = TRUE;
}

static void update_meters(ChristmasAudioAnalysis *analysis, const gint16 *bins,
			  guint count, gfloat dt)
{
	/* Match Visualization/sanalyzer/spectrum.c at the 16 ms refresh rate. */
	static const guint edges[CHRISTMAS_METER_BANDS + 1] = {
		0, 1, 2, 3, 5, 7, 10, 14, 20, 28, 40, 54, 74, 101, 137, 187, 255
	};
	gfloat fall = 0.04f * dt / 0.016f;

	for (guint i = 0; i < CHRISTMAS_METER_BANDS; i++)
	{
		gint peak = 0;
		gfloat level;

		for (guint j = edges[i]; j < edges[i + 1] && j < count; j++)
			peak = MAX(peak, bins[j]);
		peak >>= 7;
		level = peak ? logf(peak) / logf(256.0f) : 0;
		analysis->meters[i] = MAX(level, analysis->meters[i] - fall);
	}
}

typedef enum
{
	AUDIO_STEP_FRAME,
	AUDIO_STEP_IDLE,
	AUDIO_STEP_ADVANCE
} AudioStep;

static void analysis_step(ChristmasAudioAnalysis *analysis,
			  const gint16 *freq_bins, guint bin_count,
			  AudioStep step, gdouble delta_seconds)
{
	gfloat dt;
	gboolean has_frame = step == AUDIO_STEP_FRAME;
	gfloat raw_bass;
	gfloat raw_mid;
	gfloat raw_treble;
	gfloat weighted;
	gfloat flux = 0.0f;
	gfloat idle_wave;
	gfloat idle_twinkle;
	gfloat target;

	dt = (gfloat) CLAMP(delta_seconds, 0.0, (gdouble) MAX_STEP_SECONDS);
	analysis->time += dt;
	update_meters(analysis, freq_bins, has_frame ? bin_count : 0, dt);
	if (has_frame)
	{
		raw_bass = band_level(freq_bins, bin_count,
				      CHRISTMAS_BASS_START_BIN,
				      CHRISTMAS_BASS_END_BIN);
		raw_mid = band_level(freq_bins, bin_count,
				     CHRISTMAS_MID_START_BIN,
				     CHRISTMAS_MID_END_BIN);
		raw_treble = band_level(freq_bins, bin_count,
					CHRISTMAS_TREBLE_START_BIN,
					CHRISTMAS_TREBLE_END_BIN);
	}
	else
	{
		raw_bass = 0.0f;
		raw_mid = 0.0f;
		raw_treble = 0.0f;
	}
	weighted = 0.55f * raw_bass + 0.30f * raw_mid + 0.15f * raw_treble;
	if (has_frame)
	{
		flux = weighted - analysis->previous_weighted;
		if (flux < 0.0f)
			flux = 0.0f;
		analysis->previous_weighted = weighted;
	}
	else if (step == AUDIO_STEP_IDLE)
	{
		analysis->previous_weighted = 0.0f;
	}
	analysis->beat *= expf(-dt / 0.20f);
	if (analysis->beat_cooldown > 0.0f)
	{
		analysis->beat_cooldown -= dt;
		if (analysis->beat_cooldown < 0.0f)
			analysis->beat_cooldown = 0.0f;
	}
	analysis->onset = 0.0f;
	if (has_frame && flux > 0.03f &&
	    flux > analysis->flux_average * 1.15f + 0.01f)
	{
		analysis->onset = clamp01((flux - 0.015f) * 2.5f);
		if (analysis->beat_cooldown <= 0.0f)
		{
			analysis->beat = 1.0f;
			analysis->beat_count++;
			analysis->beat_cooldown = 0.12f;
		}
	}
	analysis->flux_average =
		smooth_to(analysis->flux_average, flux, dt, 0.35f, 0.35f);
	analysis->bass = smooth_to(analysis->bass, raw_bass, dt,
				  0.05f, 0.28f);
	analysis->mid = smooth_to(analysis->mid, raw_mid, dt, 0.06f, 0.30f);
	analysis->treble = smooth_to(analysis->treble, raw_treble, dt,
				     0.05f, 0.24f);
	analysis->energy = 0.45f * analysis->bass + 0.35f * analysis->mid +
			   0.20f * analysis->treble;
	if (step != AUDIO_STEP_ADVANCE)
		analysis->idle =
			step == AUDIO_STEP_IDLE || weighted < SILENCE_LEVEL;
	analysis->idle_mix = smooth_to(analysis->idle_mix,
				       analysis->idle ? 1.0f : 0.0f,
				       dt, 0.35f, 0.25f);
	analysis->beat_surge =
		clamp01(analysis->beat + 0.25f * analysis->onset);
	idle_wave = 0.5f + 0.5f * sinf(analysis->time * 1.10f);
	idle_twinkle = 0.5f + 0.5f * sinf(analysis->time * 1.70f);
	target = 0.08f + 0.55f * analysis->treble +
		 0.45f * analysis->beat +
		 analysis->idle_mix * (0.10f + 0.22f * idle_wave);
	analysis->star_pulse = smooth_to(analysis->star_pulse, clamp01(target),
					 dt, 0.08f, 0.20f);
	target = 0.10f + 0.35f * analysis->mid +
		 0.35f * analysis->treble + 0.55f * analysis->beat +
		 analysis->idle_mix * (0.15f + 0.15f * idle_twinkle);
	analysis->light_twinkle = smooth_to(analysis->light_twinkle,
					    clamp01(target), dt,
					    0.08f, 0.22f);
}

void christmas_audio_analysis_update(ChristmasAudioAnalysis *analysis,
				     const gint16 *freq_bins,
				     guint bin_count,
				     gboolean frame_valid,
				     gdouble delta_seconds)
{
	gboolean has_frame;

	if (!analysis)
		return;
	has_frame = frame_valid && freq_bins && bin_count > 0;
	analysis_step(analysis, freq_bins, bin_count,
		      has_frame ? AUDIO_STEP_FRAME : AUDIO_STEP_IDLE,
		      delta_seconds);
}

void christmas_audio_analysis_advance(ChristmasAudioAnalysis *analysis,
				      gdouble delta_seconds)
{
	if (!analysis)
		return;
	analysis_step(analysis, NULL, 0, AUDIO_STEP_ADVANCE, delta_seconds);
}
