#include <math.h>
#include <string.h>
#include <glib/gstdio.h>
#include <gmodule.h>
#include "audio-fixture-internal.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "Input/ffaudio/equalizer.h"
#include "xmms/eq_gain.h"
#include "xmms/input_eq_db.h"
#include "../Input/mpg123/mpg123.h"

extern PlayerInfo *mpg123_info;

static const int eq_bins[10] = {
	0, 4, 8, 16, 26, 78, 157, 313, 366, 418
};

static const double nominal_hz[10] = {
	31.25, 62.5, 125, 250, 500, 1000, 2000, 4000, 8000, 16000
};

typedef enum
{
	EQ_APPLY_NONE,
	EQ_APPLY_LEGACY,
	EQ_APPLY_NATIVE,
} EqApply;

static GByteArray *render_pcm(const char *path, EqApply apply, int on,
			      float preamp, const float *bands)
{
	InputCapture capture;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &capture);

	if (apply == EQ_APPLY_LEGACY)
		plugin->set_eq(on, preamp, (float *) bands);
	else if (apply == EQ_APPLY_NATIVE)
	{
		GModule *module = g_module_open(FFAUDIO_MODULE,
						G_MODULE_BIND_LOCAL);

		g_assert_nonnull(module);
		plugin->handle = module;
		g_assert_true(input_plugin_set_eq_db(plugin, on, preamp,
						     bands));
		plugin->handle = NULL;
		g_module_close(module);
	}
	plugin->play_file((char *) path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	GByteArray *pcm = g_byte_array_ref(capture.pcm);

	input_harness_close();
	return pcm;
}

static double pcm_rms(const GByteArray *pcm, guint channels, guint skip)
{
	const gint16 *samples = (const gint16 *) pcm->data;
	guint frames = pcm->len / (channels * sizeof(gint16));
	double sum = 0.0;
	guint count = 0;

	g_assert_cmpuint(frames, >, skip);
	for (guint frame = skip; frame < frames; frame++)
		for (guint c = 0; c < channels; c++)
		{
			double value = samples[frame * channels + c];

			sum += value * value;
			count++;
		}
	return sqrt(sum / count);
}

static void assert_ratio(double actual, double expected, double tolerance)
{
	g_assert_cmpfloat(fabs(actual - expected), <=, tolerance);
}

static gchar *encode_wav(AudioFixtureContext *ctx, const AudioFixturePcm *spec,
			 const char *name, GError **error)
{
	return audio_fixture_encode_custom(ctx, spec, name, "pcm_s16le",
			spec->channels == 1 ? "-ac 1 -c:a pcm_s16le -f wav" :
			"-ac 2 -c:a pcm_s16le -f wav",
			ffaudio_fixture_tags, error);
}

static gchar *encode_tone(AudioFixtureContext *ctx, double amplitude,
			  const char *name, GError **error)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 24000, 1, 1000.0);

	spec.channel[0].amplitude = amplitude;
	return encode_wav(ctx, &spec, name, error);
}

static void test_native_gains(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-eq-gains");
	GError *error = NULL;
	g_autofree gchar *path = encode_tone(ctx, 0.05, "gain.wav", &error);
	float zeros[FFAUDIO_EQ_BANDS] = { 0 };
	float band[FFAUDIO_EQ_BANDS] = { 0 };

	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autoptr(GByteArray) plain = render_pcm(path, EQ_APPLY_NONE, 0, 0,
						 zeros);
	g_autoptr(GByteArray) unity = render_pcm(path, EQ_APPLY_NATIVE, TRUE,
						 0.0f, zeros);
	g_autoptr(GByteArray) plus12 = render_pcm(path, EQ_APPLY_NATIVE, TRUE,
						 12.0f, zeros);
	g_autoptr(GByteArray) minus12 = render_pcm(path, EQ_APPLY_NATIVE, TRUE,
						 -12.0f, zeros);

	g_assert_cmpuint(unity->len, ==, plain->len);
	g_assert_cmpmem(unity->data, unity->len, plain->data, plain->len);
	double base = pcm_rms(plain, 1, 200);
	double ratio12 = pcm_rms(plus12, 1, 200) / base;
	double ratio_minus12 = pcm_rms(minus12, 1, 200) / base;

	assert_ratio(ratio12, 3.981072, 0.01);
	assert_ratio(ratio_minus12, 0.251189, 0.001);
	band[5] = 6.0f;
	g_autoptr(GByteArray) combined = render_pcm(path, EQ_APPLY_NATIVE,
						    TRUE, 6.0f, band);
	double ratio_combined = pcm_rms(combined, 1, 200) / base;

	assert_ratio(ratio_combined, 3.981072, 0.015);
	g_test_message("ffmpeg native gains: +12 %.6f -12 %.6f combined %.6f",
		       ratio12, ratio_minus12, ratio_combined);
}

static void test_native_clipping(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-eq-clipping");
	GError *error = NULL;
	g_autofree gchar *path = encode_tone(ctx, 0.4, "clip.wav", &error);
	float zeros[FFAUDIO_EQ_BANDS] = { 0 };
	float band[FFAUDIO_EQ_BANDS] = { 0 };

	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autoptr(GByteArray) plus = render_pcm(path, EQ_APPLY_NATIVE, TRUE,
					       12.0f, zeros);

	band[5] = 12.0f;
	g_autoptr(GByteArray) combined = render_pcm(path, EQ_APPLY_NATIVE,
						    TRUE, 12.0f, band);
	guint saturated = 0;
	const gint16 *samples = (const gint16 *) plus->data;
	guint count = plus->len / sizeof(gint16);

	for (guint i = 0; i < count; i++)
		if (ABS((int) samples[i]) >= 32760)
			saturated++;
	g_assert_cmpuint(saturated, >, 100);
	const gint16 *both = (const gint16 *) combined->data;
	guint both_saturated = 0;

	for (guint i = 0; i < combined->len / sizeof(gint16); i++)
		if (ABS((int) both[i]) >= 32760)
			both_saturated++;
	g_assert_cmpuint(both_saturated, >, saturated);
}

static void test_native_bounds_and_rates(void)
{
	float bands_a[FFAUDIO_EQ_BANDS] = { 0 };
	float bands_b[FFAUDIO_EQ_BANDS] = { 0 };
	FfEqualizer a, b, eq;

	bands_a[0] = 40.0f;
	bands_a[1] = -40.0f;
	bands_b[0] = 12.0f;
	bands_b[1] = -12.0f;
	ff_equalizer_set(&a, TRUE, 40.0f, bands_a, 48000);
	ff_equalizer_set(&b, TRUE, 12.0f, bands_b, 48000);
	g_assert_cmpmem(&a, sizeof a, &b, sizeof b);
	static const int rates[] = { 44100, 48000, 96000 };
	float single[FFAUDIO_EQ_BANDS] = { 0 };
	double prior = 0.0;

	single[5] = 6.0206f;
	for (guint r = 0; r < G_N_ELEMENTS(rates); r++)
	{
		int frames = rates[r];
		gfloat *probe = g_new(gfloat, frames);
		float *processed = g_new(float, frames);

		ff_equalizer_set(&eq, TRUE, 0.0f, single, rates[r]);
		for (int i = 0; i < frames; i++)
			probe[i] = 0.1f *
				sin(2.0 * M_PI * 1000.0 * i / rates[r]);
		memcpy(processed, probe, frames * sizeof(float));
		ff_equalizer_process(&eq, processed, frames, 1);
		double before = 0.0, after = 0.0;

		for (int i = frames / 2; i < frames; i++)
		{
			before += (double) probe[i] * probe[i];
			after += (double) processed[i] * processed[i];
		}
		double db = 20.0 * log10(sqrt(after / before));

		assert_ratio(db, 6.0206, 0.05);
		if (r > 0)
			g_assert_cmpfloat(fabs(db - prior), <=, 0.001);
		prior = db;
		g_free(probe);
		g_free(processed);
	}
	float high[FFAUDIO_EQ_BANDS] = { 0 };

	high[9] = 12.0f;
	ff_equalizer_set(&eq, TRUE, 0.0f, high, 32000);
	g_assert_cmpfloat(eq.band[0][9].b0, ==, 1.0);
	g_assert_cmpfloat(eq.band[0][9].b1, ==, 0.0);
	g_assert_cmpfloat(eq.band[1][9].b0, ==, 1.0);
}

static void test_native_channel_isolation_stream(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-eq-stereo");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 4096, 2, 1000.0);

	spec.channel[0].amplitude = 0.25;
	g_autofree gchar *path = encode_wav(ctx, &spec, "stereo.wav", &error);
	float band[FFAUDIO_EQ_BANDS] = { 0 };

	g_assert_no_error(error);
	g_assert_nonnull(path);
	band[5] = 6.0206f;
	g_autoptr(GByteArray) pcm = render_pcm(path, EQ_APPLY_NATIVE, TRUE,
					       0.0f, band);
	const gint16 *samples = (const gint16 *) pcm->data;
	guint frames = pcm->len / (2 * sizeof(gint16));
	int peak = 0;

	for (guint i = 0; i < frames; i++)
	{
		g_assert_cmpint(samples[i * 2 + 1], ==, 0);
		peak = MAX(peak, ABS((int) samples[i * 2]));
	}
	g_assert_cmpint(peak, >, 3000);
}

static void test_legacy_callback_parity(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-eq-legacy");
	GError *error = NULL;
	g_autofree gchar *path = encode_tone(ctx, 0.05, "legacy.wav", &error);
	float zeros[FFAUDIO_EQ_BANDS] = { 0 };
	float legacy[FFAUDIO_EQ_BANDS] = { 0 };
	gfloat converted;

	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autoptr(GByteArray) plain = render_pcm(path, EQ_APPLY_NONE, 0, 0,
						 zeros);
	double base = pcm_rms(plain, 1, 200);

	legacy[5] = 10.0f;
	g_assert_true(eq_gain_legacy_to_db(10.0, &converted));
	g_autoptr(GByteArray) old_pcm = render_pcm(path, EQ_APPLY_LEGACY,
						   TRUE, 0.0f, legacy);
	float native[FFAUDIO_EQ_BANDS] = { 0 };

	native[5] = converted;
	g_autoptr(GByteArray) new_pcm = render_pcm(path, EQ_APPLY_NATIVE,
						   TRUE, 0.0f, native);
	g_assert_cmpmem(old_pcm->data, old_pcm->len,
			new_pcm->data, new_pcm->len);
	assert_ratio(pcm_rms(old_pcm, 1, 200) / base, 2.0, 0.01);

	legacy[5] = 20.0f;
	g_assert_true(eq_gain_legacy_to_db(20.0, &converted));
	g_autoptr(GByteArray) sat_old = render_pcm(path, EQ_APPLY_LEGACY,
						   TRUE, 0.0f, legacy);
	native[5] = converted;
	g_autoptr(GByteArray) sat_new = render_pcm(path, EQ_APPLY_NATIVE,
						   TRUE, 0.0f, native);
	g_assert_cmpmem(sat_old->data, sat_old->len,
			sat_new->data, sat_new->len);
	double ratio = pcm_rms(sat_old, 1, 200) / base;
	double lost_db = 20.0 * log10(4.0) - 20.0 * log10(ratio);

	assert_ratio(ratio, 3.981072, 0.01);
	g_assert_cmpfloat(lost_db, >, 0.0);
	g_assert_cmpfloat(lost_db, <=, 0.0413);
	g_test_message("ffmpeg legacy saturation: ratio %.6f lost %.4f dB",
		       ratio, lost_db);
	legacy[5] = 0.0f;
	g_assert_true(eq_gain_legacy_to_db(10.0, &converted));
	g_autoptr(GByteArray) pre_old = render_pcm(path, EQ_APPLY_LEGACY,
						   TRUE, 10.0f, legacy);
	native[5] = 0.0f;
	g_autoptr(GByteArray) pre_new = render_pcm(path, EQ_APPLY_NATIVE,
						   TRUE, converted, native);
	g_assert_cmpmem(pre_old->data, pre_old->len,
			pre_new->data, pre_new->len);
	assert_ratio(pcm_rms(pre_old, 1, 200) / base, 2.0, 0.01);
}

static double mpg123_db(int bin)
{
	return 20.0 * log10(mpg123_info->eq_mul[bin]);
}

static void test_mpg123_native_response(void)
{
	static PlayerInfo info;
	static const float values[] = { -12.0f, -6.0f, -3.0f, 0.0f,
					3.0f, 6.0f, 12.0f };

	mpg123_info = &info;
	for (guint v = 0; v < G_N_ELEMENTS(values); v++)
		for (int band = 0; band < 10; band++)
		{
			float bands[10] = { 0 };

			bands[band] = values[v];
			mpg123_set_eq_db(TRUE, 0.0f, bands);
			g_assert_true(info.eq_active);
			for (int k = 0; k < 9; k++)
			{
				double expected = (k == band) ?
					values[v] : 0.0;

				g_assert_cmpfloat(fabs(mpg123_db(eq_bins[k]) -
						       expected), <=, 0.01);
			}
			for (int j = 418; j < 576; j++)
				g_assert_cmpfloat(info.eq_mul[j], ==,
						  info.eq_mul[417]);
		}
	float bands[10] = { 0 };

	mpg123_set_eq_db(TRUE, 0.0f, bands);
	for (int j = 0; j < 576; j++)
		assert_ratio(info.eq_mul[j], 1.0, 1e-6);
	mpg123_set_eq_db(TRUE, 12.0f, bands);
	for (int j = 0; j < 576; j++)
		assert_ratio(info.eq_mul[j], 3.981072, 0.001);
	mpg123_set_eq_db(TRUE, -12.0f, bands);
	for (int j = 0; j < 576; j++)
		assert_ratio(info.eq_mul[j], 0.251189, 0.0001);
	for (int i = 0; i < 10; i++)
		bands[i] = 6.0f;
	mpg123_set_eq_db(TRUE, 6.0f, bands);
	for (int j = 0; j < 576; j++)
		assert_ratio(info.eq_mul[j], 3.981072, 0.001);
	float clamped[10];
	float overrange[10];
	float saved[576];

	for (int i = 0; i < 10; i++)
	{
		clamped[i] = (i & 1) ? -12.0f : 12.0f;
		overrange[i] = (i & 1) ? -40.0f : 40.0f;
	}
	mpg123_set_eq_db(TRUE, 12.0f, clamped);
	memcpy(saved, info.eq_mul, sizeof saved);
	mpg123_set_eq_db(TRUE, 40.0f, overrange);
	g_assert_cmpmem(saved, sizeof saved, info.eq_mul, sizeof saved);
	float invalid[10] = { 0 };

	invalid[4] = NAN;
	g_assert_false(mpg123_set_eq_db(TRUE, NAN, bands));
	g_assert_false(mpg123_set_eq_db(TRUE, 0.0f, invalid));
	g_assert_true(mpg123_set_eq_db(FALSE, 0.0f, bands));
	g_assert_false(info.eq_active);
}

static void test_mpg123_legacy_and_frequency(void)
{
	static PlayerInfo info;
	float legacy[10] = { 0 };
	float native[10] = { 0 };
	float legacy_mul[576];
	gfloat converted;

	mpg123_info = &info;
	legacy[5] = 10.0f;
	mpg123_set_eq(TRUE, 0.0f, legacy);
	memcpy(legacy_mul, info.eq_mul, sizeof legacy_mul);
	g_assert_true(eq_gain_legacy_to_db(10.0, &converted));
	native[5] = converted;
	mpg123_set_eq_db(TRUE, 0.0f, native);
	for (int j = 0; j < 576; j++)
		g_assert_cmpfloat(fabs(info.eq_mul[j] - legacy_mul[j]), <=,
				  1e-4f * legacy_mul[j]);
	g_assert_cmpfloat(fabs(mpg123_db(eq_bins[5]) - 6.0206), <=, 0.01);

	legacy[5] = 20.0f;
	mpg123_set_eq(TRUE, 0.0f, legacy);
	double db = mpg123_db(eq_bins[5]);
	double lost_db = 20.0 * log10(4.0) - db;

	g_assert_cmpfloat(fabs(db - 12.0), <=, 0.01);
	g_assert_cmpfloat(lost_db, >, 0.04);
	g_assert_cmpfloat(lost_db, <=, 0.0413);
	g_test_message("mpg123 legacy saturation: db %.4f lost %.4f dB",
		       db, lost_db);

	double hz[10];
	double ratio = 96000.0 / 44100.0;
	double ref[10];

	mpg123_eq_set_rate(44100);
	mpg123_eq_get_band_hz(hz);
	for (int i = 1; i < 10; i++)
		assert_ratio(hz[i], eq_bins[i] * 44100.0 / 1152.0, 1e-9);
	mpg123_eq_set_rate(96000);
	mpg123_eq_get_band_hz(hz);
	for (int i = 0; i < 10; i++)
	{
		ref[i] = hz[i];
		g_assert_cmpfloat(hz[i], >, 0.0);
		if (i > 0)
			g_assert_cmpfloat(hz[i], >, hz[i - 1]);
	}
	mpg123_eq_set_rate(44100);
	mpg123_eq_get_band_hz(hz);
	for (int i = 0; i < 10; i++)
		assert_ratio(hz[i] * ratio, ref[i], 1e-6);
	mpg123_eq_set_rate(0);
	mpg123_eq_get_band_hz(hz);
	for (int i = 0; i < 10; i++)
		assert_ratio(hz[i], nominal_hz[i], 1e-9);
}

void ffaudio_register_eq_native_tests(void)
{
	g_test_add_func("/ffaudio/eq/native-gains", test_native_gains);
	g_test_add_func("/ffaudio/eq/native-clipping", test_native_clipping);
	g_test_add_func("/ffaudio/eq/native-bounds-rates",
			test_native_bounds_and_rates);
	g_test_add_func("/ffaudio/eq/native-channel-isolation",
			test_native_channel_isolation_stream);
	g_test_add_func("/ffaudio/eq/legacy-callback-parity",
			test_legacy_callback_parity);
	g_test_add_func("/mpg123/eq/native-response",
			test_mpg123_native_response);
	g_test_add_func("/mpg123/eq/legacy-frequency",
			test_mpg123_legacy_and_frequency);
}
