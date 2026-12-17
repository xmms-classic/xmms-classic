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

void christmas_audio_analysis_update(ChristmasAudioAnalysis *analysis,
				     const gint16 *freq_bins,
				     guint bin_count,
				     gboolean frame_valid,
				     gdouble delta_seconds)
{
	gfloat dt;
	gboolean has_frame;
	gfloat raw_bass;
	gfloat raw_mid;
	gfloat raw_treble;
	gfloat weighted;
	gfloat flux = 0.0f;
	gfloat idle_wave;
	gfloat idle_twinkle;
	gfloat idle_bob;
	gfloat idle_snow;
	gfloat idle_camera;
	gfloat target;

	if (!analysis)
		return;
	dt = (gfloat) CLAMP(delta_seconds, 0.0, (gdouble) MAX_STEP_SECONDS);
	analysis->time += dt;
	has_frame = frame_valid && freq_bins && bin_count > 0;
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
	else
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
	analysis->idle = !has_frame || weighted < SILENCE_LEVEL;
	analysis->idle_mix = smooth_to(analysis->idle_mix,
				       analysis->idle ? 1.0f : 0.0f,
				       dt, 0.35f, 0.25f);
	analysis->beat_surge =
		clamp01(analysis->beat + 0.25f * analysis->onset);
	idle_wave = 0.5f + 0.5f * sinf(analysis->time * 1.10f);
	idle_twinkle = 0.5f + 0.5f * sinf(analysis->time * 1.70f);
	idle_bob = 0.5f + 0.5f * sinf(analysis->time * 1.30f);
	idle_snow = 0.5f + 0.5f * sinf(analysis->time * 0.70f);
	idle_camera = 0.5f + 0.5f * sinf(analysis->time * 0.50f);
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
	target = 0.08f + 0.45f * analysis->bass +
		 0.25f * analysis->mid + 0.30f * analysis->beat +
		 analysis->idle_mix * (0.10f + 0.12f * idle_bob);
	analysis->ornament_bob = smooth_to(analysis->ornament_bob,
					   clamp01(target), dt,
					   0.08f, 0.20f);
	target = 0.35f + 0.20f * analysis->mid +
		 0.25f * analysis->treble + 0.35f * analysis->beat +
		 analysis->idle_mix * (0.20f + 0.08f * idle_snow);
	analysis->snow_speed = smooth_to(analysis->snow_speed,
					 CLAMP(target, 0.0f, 1.2f),
					 dt, 0.10f, 0.25f);
	target = 0.18f + 0.30f * analysis->bass +
		 0.25f * analysis->mid + 0.15f * analysis->treble +
		 0.20f * analysis->beat +
		 analysis->idle_mix * (0.15f + 0.10f * idle_camera);
	analysis->camera_drift = smooth_to(analysis->camera_drift,
					   clamp01(target), dt,
					   0.10f, 0.25f);
}
