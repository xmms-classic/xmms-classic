/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <glib.h>
#include <math.h>
#include <string.h>

#include "audio_analysis.h"

static void fill_band(gint16 *bins, guint start, guint end, gint16 value)
{
	guint i;

	for (i = start; i < end; i++)
		bins[i] = value;
}

static void settle_silence(ChristmasAudioAnalysis *analysis, guint frames)
{
	gint16 silence[CHRISTMAS_AUDIO_BINS] = { 0 };
	guint i;

	for (i = 0; i < frames; i++)
		christmas_audio_analysis_update(analysis, silence,
						CHRISTMAS_AUDIO_BINS,
						TRUE, 1.0 / 60.0);
}

static void test_band_assignment(void)
{
	ChristmasAudioAnalysis analysis;
	gint16 bins[CHRISTMAS_AUDIO_BINS];
	guint i;

	christmas_audio_analysis_init(&analysis);
	memset(bins, 0, sizeof (bins));
	fill_band(bins, CHRISTMAS_BASS_START_BIN, CHRISTMAS_BASS_END_BIN,
		  20000);
	for (i = 0; i < 60; i++)
		christmas_audio_analysis_update(&analysis, bins,
						CHRISTMAS_AUDIO_BINS,
						TRUE, 1.0 / 60.0);
	g_assert_cmpfloat(analysis.bass, >, 0.4f);
	g_assert_cmpfloat(analysis.mid, <, 0.01f);
	g_assert_cmpfloat(analysis.treble, <, 0.01f);

	christmas_audio_analysis_init(&analysis);
	memset(bins, 0, sizeof (bins));
	fill_band(bins, CHRISTMAS_MID_START_BIN, CHRISTMAS_MID_END_BIN,
		  20000);
	for (i = 0; i < 60; i++)
		christmas_audio_analysis_update(&analysis, bins,
						CHRISTMAS_AUDIO_BINS,
						TRUE, 1.0 / 60.0);
	g_assert_cmpfloat(analysis.mid, >, 0.4f);
	g_assert_cmpfloat(analysis.bass, <, 0.01f);
	g_assert_cmpfloat(analysis.treble, <, 0.01f);

	christmas_audio_analysis_init(&analysis);
	memset(bins, 0, sizeof (bins));
	fill_band(bins, CHRISTMAS_TREBLE_START_BIN,
		  CHRISTMAS_TREBLE_END_BIN, 20000);
	for (i = 0; i < 60; i++)
		christmas_audio_analysis_update(&analysis, bins,
						CHRISTMAS_AUDIO_BINS,
						TRUE, 1.0 / 60.0);
	g_assert_cmpfloat(analysis.treble, >, 0.4f);
	g_assert_cmpfloat(analysis.bass, <, 0.01f);
	g_assert_cmpfloat(analysis.mid, <, 0.01f);
}

static void test_beat_onset_triggering(void)
{
	ChristmasAudioAnalysis analysis;
	gint16 bins[CHRISTMAS_AUDIO_BINS] = { 0 };
	gfloat beat_after_onset;
	guint i;

	christmas_audio_analysis_init(&analysis);
	settle_silence(&analysis, 30);
	fill_band(bins, CHRISTMAS_BASS_START_BIN, CHRISTMAS_BASS_END_BIN,
		  18000);
	christmas_audio_analysis_update(&analysis, bins, CHRISTMAS_AUDIO_BINS,
					TRUE, 1.0 / 60.0);
	g_assert_cmpuint(analysis.beat_count, ==, 1);
	g_assert_cmpfloat(analysis.beat, >, 0.8f);
	g_assert_cmpfloat(analysis.onset, >, 0.1f);
	beat_after_onset = analysis.beat;
	for (i = 0; i < 8; i++)
		christmas_audio_analysis_update(&analysis, bins,
						CHRISTMAS_AUDIO_BINS,
						TRUE, 1.0 / 60.0);
	g_assert_cmpuint(analysis.beat_count, ==, 1);
	g_assert_cmpfloat(analysis.beat, <, beat_after_onset);
	settle_silence(&analysis, 60);
	g_assert_cmpfloat(analysis.beat, <, 0.05f);
	christmas_audio_analysis_update(&analysis, bins, CHRISTMAS_AUDIO_BINS,
					TRUE, 1.0 / 60.0);
	g_assert_cmpuint(analysis.beat_count, ==, 2);
	g_assert_cmpfloat(analysis.beat, >, 0.8f);
}

static void test_smooth_decay(void)
{
	ChristmasAudioAnalysis analysis;
	gint16 bins[CHRISTMAS_AUDIO_BINS] = { 0 };
	gfloat peak;
	guint i;

	christmas_audio_analysis_init(&analysis);
	fill_band(bins, CHRISTMAS_BASS_START_BIN, CHRISTMAS_BASS_END_BIN,
		  22000);
	for (i = 0; i < 30; i++)
		christmas_audio_analysis_update(&analysis, bins,
						CHRISTMAS_AUDIO_BINS,
						TRUE, 1.0 / 60.0);
	peak = analysis.bass;
	g_assert_cmpfloat(peak, >, 0.5f);
	memset(bins, 0, sizeof (bins));
	christmas_audio_analysis_update(&analysis, bins, CHRISTMAS_AUDIO_BINS,
					TRUE, 1.0 / 60.0);
	g_assert_cmpfloat(analysis.bass, <, peak);
	g_assert_cmpfloat(analysis.bass, >, peak * 0.5f);
	for (i = 0; i < 120; i++)
		christmas_audio_analysis_update(&analysis, bins,
						CHRISTMAS_AUDIO_BINS,
						TRUE, 1.0 / 60.0);
	g_assert_cmpfloat(analysis.bass, <, 0.01f);
	g_assert_cmpfloat(analysis.energy, <, 0.01f);
	g_assert_cmpfloat(analysis.beat, <, 0.01f);
}

static void test_silence_enters_idle(void)
{
	ChristmasAudioAnalysis analysis;
	gint16 bins[CHRISTMAS_AUDIO_BINS] = { 0 };
	guint i;

	christmas_audio_analysis_init(&analysis);
	for (i = 0; i < 30; i++)
		christmas_audio_analysis_update(&analysis, bins,
						CHRISTMAS_AUDIO_BINS,
						TRUE, 1.0 / 60.0);
	g_assert_true(analysis.idle);
	g_assert_cmpfloat(analysis.bass, <, 0.01f);
	g_assert_cmpfloat(analysis.mid, <, 0.01f);
	g_assert_cmpfloat(analysis.treble, <, 0.01f);
	g_assert_cmpfloat(analysis.beat, <, 0.01f);
	g_assert_cmpfloat(analysis.idle_mix, >, 0.4f);
	g_assert_cmpfloat(analysis.star_pulse, >, 0.05f);
	g_assert_cmpfloat(analysis.light_twinkle, >, 0.05f);
}

static void test_invalid_frame_idle_and_transitions(void)
{
	ChristmasAudioAnalysis analysis;
	gint16 bins[CHRISTMAS_AUDIO_BINS] = { 0 };
	gint16 stale[CHRISTMAS_AUDIO_BINS];
	gfloat before;
	guint i;

	christmas_audio_analysis_init(&analysis);
	fill_band(bins, CHRISTMAS_MID_START_BIN, CHRISTMAS_MID_END_BIN,
		  20000);
	for (i = 0; i < 30; i++)
		christmas_audio_analysis_update(&analysis, bins,
						CHRISTMAS_AUDIO_BINS,
						TRUE, 1.0 / 60.0);
	g_assert_false(analysis.idle);
	memcpy(stale, bins, sizeof (stale));
	christmas_audio_analysis_update(&analysis, stale,
					CHRISTMAS_AUDIO_BINS, FALSE,
					1.0 / 60.0);
	g_assert_true(analysis.idle);
	before = analysis.mid;
	g_assert_cmpfloat(before, >, 0.3f);
	for (i = 0; i < 90; i++)
		christmas_audio_analysis_update(&analysis, stale,
						CHRISTMAS_AUDIO_BINS, FALSE,
						1.0 / 60.0);
	g_assert_true(analysis.idle);
	g_assert_cmpfloat(analysis.mid, <, 0.01f);
	g_assert_cmpfloat(analysis.energy, <, 0.01f);
	g_assert_cmpfloat(analysis.beat, <, 0.01f);
	christmas_audio_analysis_update(&analysis, NULL, 0, TRUE, 1.0 / 60.0);
	g_assert_true(analysis.idle);
	for (i = 0; i < 120; i++)
	{
		gboolean valid = (i % 3) != 0;

		christmas_audio_analysis_update(
			&analysis, valid ? bins : NULL,
			valid ? CHRISTMAS_AUDIO_BINS : 0, valid,
			(i % 7) ? (1.0 / 60.0) : 0.0);
		g_assert_true(isfinite(analysis.bass));
		g_assert_true(isfinite(analysis.mid));
		g_assert_true(isfinite(analysis.treble));
		g_assert_true(isfinite(analysis.star_pulse));
		g_assert_true(isfinite(analysis.light_twinkle));
		g_assert_cmpfloat(analysis.bass, >=, 0.0f);
		g_assert_cmpfloat(analysis.bass, <=, 1.0f);
		g_assert_cmpfloat(analysis.star_pulse, >=, 0.0f);
		g_assert_cmpfloat(analysis.star_pulse, <=, 1.0f);
	}
}

static void test_desk_spectrum(void)
{
	ChristmasAudioAnalysis audio;
	gint16 bins[CHRISTMAS_AUDIO_BINS] = { 0 };

	christmas_audio_analysis_init(&audio);
	bins[19] = 1024;
	bins[20] = 512;
	bins[27] = 2048;
	bins[254] = 8192;
	christmas_audio_analysis_update(&audio, bins, G_N_ELEMENTS(bins), TRUE, 0.016);
	g_assert_cmpfloat_with_epsilon(audio.meters[7], 0.375f, 0.001f);
	g_assert_cmpfloat_with_epsilon(audio.meters[8], 0.5f, 0.001f);
	g_assert_cmpfloat_with_epsilon(audio.meters[15], 0.75f, 0.001f);
	g_assert_cmpfloat(audio.meters[9], ==, 0);
	christmas_audio_analysis_update(&audio, bins, 20, TRUE, 0.032);
	g_assert_cmpfloat_with_epsilon(audio.meters[7], 0.375f, 0.001f);
	g_assert_cmpfloat_with_epsilon(audio.meters[8], 0.42f, 0.001f);
	christmas_audio_analysis_update(&audio, NULL, 0, FALSE, 0.016);
	g_assert_cmpfloat_with_epsilon(audio.meters[8], 0.38f, 0.001f);
	settle_silence(&audio, 30);
	for (guint i = 0; i < CHRISTMAS_METER_BANDS; i++)
		g_assert_cmpfloat(audio.meters[i], ==, 0);
}

static void test_advance_between_audio_updates(void)
{
	ChristmasAudioAnalysis analysis;
	gint16 bins[CHRISTMAS_AUDIO_BINS] = { 0 };
	gfloat beat;
	gfloat pulse;
	gdouble before;
	guint i;

	christmas_audio_analysis_init(&analysis);
	settle_silence(&analysis, 30);
	fill_band(bins, CHRISTMAS_BASS_START_BIN, CHRISTMAS_BASS_END_BIN,
		  18000);
	christmas_audio_analysis_update(&analysis, bins, CHRISTMAS_AUDIO_BINS,
					TRUE, 1.0 / 60.0);
	g_assert_cmpuint(analysis.beat_count, ==, 1);
	beat = analysis.beat;
	for (i = 0; i < 12; i++)
	{
		before = analysis.time;
		christmas_audio_analysis_advance(&analysis, 1.0 / 60.0);
		g_assert_cmpfloat(analysis.time, >, before);
		g_assert_true(isfinite(analysis.star_pulse));
		g_assert_true(isfinite(analysis.light_twinkle));
	}
	g_assert_cmpuint(analysis.beat_count, ==, 1);
	g_assert_cmpfloat(analysis.beat, <, beat);
	christmas_audio_analysis_update(&analysis, bins, CHRISTMAS_AUDIO_BINS,
					TRUE, 1.0 / 60.0);
	g_assert_cmpuint(analysis.beat_count, ==, 1);
	g_assert_cmpfloat(analysis.onset, <, 0.01f);
	g_assert_cmpfloat(analysis.beat, <, 0.8f);

	christmas_audio_analysis_init(&analysis);
	christmas_audio_analysis_advance(&analysis, 1.0 / 60.0);
	pulse = analysis.star_pulse;
	for (i = 0; i < 30; i++)
		christmas_audio_analysis_advance(&analysis, 1.0 / 60.0);
	g_assert_cmpfloat(analysis.star_pulse, >, pulse);
	g_assert_cmpfloat(analysis.time, >, 0.48);
	before = analysis.time;
	christmas_audio_analysis_advance(&analysis, 10.0);
	g_assert_cmpfloat(analysis.time - before, <=, 0.251);
	g_assert_cmpuint(analysis.beat_count, ==, 0);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/christmas-tree/audio/advance-between-updates",
			test_advance_between_audio_updates);
	g_test_add_func("/christmas-tree/audio/desk-spectrum", test_desk_spectrum);
	g_test_add_func("/christmas-tree/audio/band-assignment",
			test_band_assignment);
	g_test_add_func("/christmas-tree/audio/beat-onset",
			test_beat_onset_triggering);
	g_test_add_func("/christmas-tree/audio/smooth-decay",
			test_smooth_decay);
	g_test_add_func("/christmas-tree/audio/silence-idle",
			test_silence_enters_idle);
	g_test_add_func("/christmas-tree/audio/invalid-idle-transitions",
			test_invalid_frame_idle_and_transitions);
	return g_test_run();
}
