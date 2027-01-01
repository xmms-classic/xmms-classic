#include <math.h>
#include <string.h>
#include <glib/gstdio.h>
#include <gmodule.h>
#include "audio-fixture-internal.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "Input/ffaudio/equalizer.h"
#include "xmms/input_eq_db.h"

static double gain_amp(double db)
{
	return pow(10.0, db / 20.0);
}

static double probe_response(const FfEqualizer *eq, double hz)
{
	FfEqualizer copy = *eq;
	int rate = copy.rate;
	int frames = rate;
	gfloat *probe = g_new(gfloat, frames);
	double amplitude = 0.1;

	for (int i = 0; i < frames; i++)
		probe[i] = amplitude *
			   sin(2.0 * M_PI * hz * i / (double) rate);
	float *processed = g_new(float, frames);

	memcpy(processed, probe, frames * sizeof(float));
	ff_equalizer_process(&copy, processed, frames, 1);
	double probe_rms = 0.0, processed_rms = 0.0;

	for (int i = frames / 2; i < frames; i++)
	{
		probe_rms += (double) probe[i] * probe[i];
		processed_rms += (double) processed[i] * processed[i];
	}
	g_free(probe);
	g_free(processed);
	return sqrt(processed_rms / probe_rms);
}

static void test_eq_response(void)
{
	static const float values[] = { -12.0f, -6.0f, -3.0f, 0.0f,
					3.0f, 6.0f, 12.0f };
	FfEqualizer eq;

	for (guint v = 0; v < G_N_ELEMENTS(values); v++)
		for (int band = 0; band < FFAUDIO_EQ_BANDS; band++)
		{
			float bands[FFAUDIO_EQ_BANDS] = { 0 };

			bands[band] = values[v];
			ff_equalizer_set(&eq, TRUE, 0.0f, bands, 48000);
			double actual_db = 20.0 *
				log10(probe_response(&eq, ffaudio_eq_band_hz[band]));
			g_assert_cmpfloat(fabs(actual_db - values[v]), <=, 0.05);
		}
	float flat[FFAUDIO_EQ_BANDS] = { 0 };

	ff_equalizer_set(&eq, TRUE, 0.0f, flat, 48000);
	g_assert_cmpfloat(fabs(probe_response(&eq, 1000.0) - 1.0), <=, 1e-6);
}

static void test_eq_preamp(void)
{
	FfEqualizer eq;
	float bands[FFAUDIO_EQ_BANDS] = { 0 };

	for (float preamp = -12.0f; preamp <= 12.0f; preamp += 4.0f)
	{
		ff_equalizer_set(&eq, TRUE, preamp, bands, 44100);
		double actual = probe_response(&eq, 1000.0);
		double expected = gain_amp(preamp);

		g_assert_cmpfloat(fabs(actual - expected), <=, 1e-5);
	}
	float rock[FFAUDIO_EQ_BANDS] = { 8.0f, 4.8f, -5.6f, -8.0f, -3.2f,
					 4.0f, 8.8f, 11.2f, 11.2f, 11.2f };
	FfEqualizer base;

	ff_equalizer_set(&base, TRUE, 0.0f, rock, 44100);
	ff_equalizer_set(&eq, TRUE, 3.0f, rock, 44100);
	for (int i = 0; i < FFAUDIO_EQ_BANDS; i++)
	{
		double flat_amp = probe_response(&base, ffaudio_eq_band_hz[i]);
		double pre_amp = probe_response(&eq, ffaudio_eq_band_hz[i]);
		double ratio = pre_amp / flat_amp;

		g_assert_cmpfloat(fabs(ratio - gain_amp(3.0)), <=, 1e-5);
	}
}

static void test_eq_preset_rock(void)
{
	static const float rock[FFAUDIO_EQ_BANDS] = {
		8.0f, 4.8f, -5.6f, -8.0f, -3.2f, 4.0f, 8.8f, 11.2f, 11.2f, 11.2f
	};
	FfEqualizer eq;

	ff_equalizer_set(&eq, TRUE, 0.0f, rock, 48000);
	for (int i = 0; i < FFAUDIO_EQ_BANDS; i++)
	{
		double response = probe_response(&eq, ffaudio_eq_band_hz[i]);

		g_assert_true(isfinite(response));
		g_assert_cmpfloat(response, >, 0.0);
	}
}

static void test_eq_presets_all(void)
{
	static const float presets[][FFAUDIO_EQ_BANDS] = {
		{ 0, 0, 0, 0, 0, 0, -7.2f, -7.2f, -7.2f, -9.6f },
		{ 0, 0, 3.2f, 5.6f, 5.6f, 5.6f, 3.2f, 0, 0, 0 },
		{ 9.6f, 7.2f, 2.4f, 0, 0, -5.6f, -7.2f, -7.2f, 0, 0 },
		{ 7.2f, 5.6f, 0, -7.2f, -4.8f, 1.6f, 8.0f, 11.2f, 12.0f, 12.0f },
		{ 9.6f, 9.6f, 9.6f, 5.6f, 1.6f, -4.0f, -8.0f, -10.4f, -11.2f, -11.2f },
		{ -9.6f, -9.6f, -9.6f, -4.0f, 2.4f, 11.2f, 16.0f, 16.0f, 16.0f, 16.8f },
		{ 4.8f, 11.2f, 5.6f, -3.2f, -2.4f, 1.6f, 4.8f, 9.6f, 12.8f, 14.4f },
		{ 10.4f, 10.4f, 5.6f, 5.6f, 0, -4.8f, -4.8f, -4.8f, 0, 0 },
		{ -4.8f, 0, 4.0f, 5.6f, 5.6f, 5.6f, 4.0f, 2.4f, 2.4f, 2.4f },
		{ 7.2f, 7.2f, 0, 0, 0, 0, 0, 0, 7.2f, 7.2f },
		{ -1.6f, 4.8f, 7.2f, 8.0f, 5.6f, 0, -2.4f, -2.4f, -1.6f, -1.6f },
		{ 0, 0, 0, -5.6f, 0, 6.4f, 6.4f, 0, 0, 0 },
		{ 8.0f, 4.8f, -5.6f, -8.0f, -3.2f, 4.0f, 8.8f, 11.2f, 11.2f, 11.2f },
		{ -2.4f, -4.8f, -4.0f, 0, 4.0f, 5.6f, 8.8f, 9.6f, 11.2f, 9.6f },
		{ 4.0f, 4.0f, 2.4f, 0, -4.0f, -5.6f, -3.2f, 0, 2.4f, 8.8f },
		{ 4.8f, 1.6f, 0, -2.4f, 0, 4.0f, 8.0f, 9.6f, 11.2f, 12.0f },
		{ 8.0f, 5.6f, 0, -5.6f, -4.8f, 0, 8.0f, 9.6f, 9.6f, 8.8f },
	};
	FfEqualizer eq;

	for (guint i = 0; i < G_N_ELEMENTS(presets); i++)
	{
		ff_equalizer_set(&eq, TRUE, 0.0f, presets[i], 48000);
		for (int band = 0; band < FFAUDIO_EQ_BANDS; band++)
		{
			double response = probe_response(&eq,
					ffaudio_eq_band_hz[band]);

			g_assert_true(isfinite(response));
			g_assert_cmpfloat(response, >, 0.0);
		}
	}
}

static void test_eq_effect_chain(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-mp3-eq");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "eq-chain");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 1000.0);
	g_autofree gchar *path = ffaudio_fixture_encode_mp3(
		ctx, &spec, "eq.mp3", NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	InputCapture plain, bypass, boosted;
	InputPlugin *plugin;

	plugin = input_harness_open(FFAUDIO_MODULE, &plain);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_autoptr(GByteArray) plain_pcm = g_byte_array_ref(plain.pcm);
	g_autoptr(GByteArray) plain_vis = g_byte_array_ref(plain.vis);
	input_harness_close();

	plugin = input_harness_open(FFAUDIO_MODULE, &bypass);
	float zeros[FFAUDIO_EQ_BANDS] = { 0 };
	plugin->set_eq(FALSE, 0.0f, zeros);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_autoptr(GByteArray) bypass_pcm = g_byte_array_ref(bypass.pcm);
	input_harness_close();

	g_assert_cmpuint(bypass_pcm->len, ==, plain_pcm->len);
	g_assert_cmpmem(bypass_pcm->data, bypass_pcm->len,
			plain_pcm->data, plain_pcm->len);

	plugin = input_harness_open(FFAUDIO_MODULE, &boosted);
	float bands[FFAUDIO_EQ_BANDS] = { 0 };

	bands[5] = 6.0f;
	plugin->set_eq(TRUE, 0.0f, bands);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_autoptr(GByteArray) boosted_pcm = g_byte_array_ref(boosted.pcm);
	g_autoptr(GByteArray) boosted_vis = g_byte_array_ref(boosted.vis);
	input_harness_close();

	g_assert_cmpuint(boosted_pcm->len, ==, plain_pcm->len);
	g_assert_cmpuint(boosted_vis->len, ==, plain_pcm->len);

	g_assert_cmpmem(boosted_vis->data, boosted_vis->len,
			bypass_pcm->data, bypass_pcm->len);
	double plain_rms = 0, boosted_rms = 0;
	const gint16 *p = (const gint16 *)plain_pcm->data;
	const gint16 *b = (const gint16 *)boosted_pcm->data;

	for (guint i = 0; i < plain_pcm->len / sizeof(gint16); i++)
	{
		plain_rms += (double)p[i] * p[i];
		boosted_rms += (double)b[i] * b[i];
	}
	guint count = plain_pcm->len / sizeof(gint16);
	plain_rms = sqrt(plain_rms / count);
	boosted_rms = sqrt(boosted_rms / count);
	double expected = pow(2.0, 6.0 / 10.0);

	g_test_message("mp3-eq: rms %.1f -> %.1f, expected ratio %.3f, got %.3f",
		       plain_rms, boosted_rms, expected,
		       boosted_rms / plain_rms);
	g_assert_cmpfloat(boosted_rms / plain_rms, >, expected * 0.85);
	g_assert_cmpfloat(boosted_rms / plain_rms, <, expected * 1.15);
}

static void test_eq_channel_isolation(void)
{
	const int frames = 1024;
	FfEqualizer eq;
	float bands[FFAUDIO_EQ_BANDS] = { 0 };

	bands[5] = 6.0206f;
	for (int side = 0; side < 2; side++)
	{
		gfloat *buffer = g_new0(gfloat, frames * 2);

		ff_equalizer_set(&eq, TRUE, 0.0f, bands, 48000);
		buffer[17 * 2 + side] = 0.5f;
		int offset = 0;
		int chunks[] = { 37, 111, 255, 512, 109 };

		for (guint c = 0; c < G_N_ELEMENTS(chunks); c++)
		{
			int count = MIN(chunks[c], frames - offset);

			ff_equalizer_process(&eq, buffer + offset * 2,
					     count, 2);
			offset += count;
		}
		g_assert_cmpint(offset, ==, frames);
		float peak = 0.0f;

		for (int i = 0; i < frames; i++)
		{
			g_assert_cmpfloat(buffer[i * 2 + (1 - side)], ==,
					  0.0f);
			peak = MAX(peak, fabsf(buffer[i * 2 + side]));
		}
		g_assert_cmpfloat(peak, >, 0.5f);
		g_free(buffer);
	}
}

static double reference_biquad_tick(FfBiquad *b, double x)
{
	double y = b->b0 * x + b->b1 * b->x1 + b->b2 * b->x2 -
		   b->a1 * b->y1 - b->a2 * b->y2;

	b->x2 = b->x1;
	b->x1 = x;
	b->y2 = b->y1;
	b->y1 = y;
	return y;
}

static void reference_process(const FfEqualizer *eq, float *samples,
			      int frames, int channels)
{
	FfEqualizer reference = *eq;

	for (int i = 0; i < frames; i++)
		for (int c = 0; c < channels; c++)
		{
			double value = reference.preamp *
				       samples[i * channels + c];

			for (int band = 0; band < FFAUDIO_EQ_BANDS; band++)
				value = reference_biquad_tick(
					&reference.band[c][band], value);
			samples[i * channels + c] = value;
		}
}

static void test_eq_zero_band_skip(void)
{
	static const float curves[][FFAUDIO_EQ_BANDS] = {
		{ 0 },
		{ 8.0f, 0.0f, -5.6f, 0.0f, 0.0f, 4.0f, 0.0f, 11.2f, 0.0f, 0.0f },
		{ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 12.0f },
	};
	static const float preamps[] = { 0.0f, 3.0f, -6.0f };
	const int frames = 257;
	const int channels = 2;
	const int count = frames * channels;

	for (guint curve = 0; curve < G_N_ELEMENTS(curves); curve++)
		for (guint p = 0; p < G_N_ELEMENTS(preamps); p++)
		{
			FfEqualizer eq;
			float *input = g_new(float, count);
			float *expected = g_new(float, count);
			float *actual = g_new(float, count);
			guint32 state = 12345u + curve * 97u + p;

			for (int i = 0; i < count; i++)
			{
				state = state * 1664525u + 1013904223u;
				input[i] = ((float)(state >> 8) + 0.5f) /
					16777216.0f * 1.2f - 0.6f;
			}
			ff_equalizer_set(&eq, TRUE, preamps[p], curves[curve],
					 48000);
			memcpy(expected, input, count * sizeof(float));
			reference_process(&eq, expected, frames, channels);
			for (int band = 0; band < FFAUDIO_EQ_BANDS; band++)
				if (curves[curve][band] == 0.0f)
					for (int c = 0; c < 2; c++)
						eq.band[c][band].x1 =
						eq.band[c][band].x2 =
						eq.band[c][band].y1 =
						eq.band[c][band].y2 = NAN;
			memcpy(actual, input, count * sizeof(float));
			ff_equalizer_process(&eq, actual, frames, channels);
			g_assert_cmpmem(actual, count * sizeof(float),
					expected, count * sizeof(float));
			g_free(input);
			g_free(expected);
			g_free(actual);
		}
}

static void test_eq_db_extension(void)
{
	GModule *module = g_module_open(FFAUDIO_MODULE, G_MODULE_BIND_LOCAL);
	gpointer symbol = NULL;
	InputPlugin *plugin;
	const XmmsInputEqDbV1 *ext;
	gfloat zeros[FFAUDIO_EQ_BANDS] = { 0 };
	double hz[FFAUDIO_EQ_BANDS];
	guint i;

	g_assert_nonnull(module);
	g_assert_true(g_module_symbol(module, "get_iplugin_info", &symbol));
	g_assert_nonnull(symbol);
	plugin = ((InputPlugin *(*)(void)) symbol)();
	g_assert_nonnull(plugin);
	plugin->handle = module;
	ext = input_eq_db_lookup(plugin);
	g_assert_nonnull(ext);
	g_assert_cmpuint(ext->magic, ==, XMMS_INPUT_EQ_DB_V1_MAGIC);
	g_assert_cmpuint(ext->version, ==, XMMS_INPUT_EQ_DB_V1_VERSION);
	g_assert_cmpuint(ext->struct_size, ==, sizeof (XmmsInputEqDbV1));
	g_assert_true(ext->plugin == plugin);
	g_assert_nonnull(ext->set_eq_db);
	g_assert_nonnull(ext->get_band_hz);
	g_assert_nonnull(plugin->set_eq);
	g_assert_cmpuint(ext->band_count, ==, FFAUDIO_EQ_BANDS);
	g_assert_true(ext->get_band_hz(hz));
	for (i = 0; i < FFAUDIO_EQ_BANDS; i++)
		g_assert_cmpfloat(hz[i], ==, ffaudio_eq_band_hz[i]);
	g_assert_true(input_plugin_set_eq_db(plugin, FALSE, 0.0f, zeros));
	plugin->set_eq(FALSE, 0.0f, zeros);
	plugin->handle = NULL;
	g_module_close(module);
}

static GByteArray *render_aac_eq(const char *path, int apply_eq,
				 const float *bands)
{
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	if (apply_eq == 0)
		plugin->set_eq(FALSE, 0.0f, (float *) bands);
	else if (apply_eq == 1)
	{
		GModule *module = g_module_open(FFAUDIO_MODULE,
						G_MODULE_BIND_LOCAL);

		g_assert_nonnull(module);
		plugin->handle = module;
		g_assert_true(input_plugin_set_eq_db(plugin, TRUE, 0.0f,
						     bands));
		plugin->handle = NULL;
		g_module_close(module);
	}
	plugin->play_file((char *) path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	GByteArray *pcm = g_byte_array_ref(audio.pcm);

	input_harness_close();
	return pcm;
}

static double pcm_rms(const GByteArray *pcm)
{
	const gint16 *samples = (const gint16 *) pcm->data;
	guint count = pcm->len / sizeof(gint16);
	double sum = 0.0;

	g_assert_cmpuint(count, >, 0);
	for (guint i = 0; i < count; i++)
		sum += (double) samples[i] * samples[i];
	return sqrt(sum / count);
}

static void test_aac_equalizer(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-aac-eq");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 1000.0);
	g_autofree gchar *path = audio_fixture_encode_custom(
		ctx, &spec, "eq.m4a", "aac", "-ac 1 -c:a aac -f ipod",
		ffaudio_fixture_tags, &error);
	float zeros[FFAUDIO_EQ_BANDS] = { 0 };
	float rock[FFAUDIO_EQ_BANDS] = {
		8.0f, 4.8f, -5.6f, -8.0f, -3.2f, 4.0f, 8.8f, 11.2f, 11.2f, 11.2f
	};

	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autoptr(GByteArray) plain = render_aac_eq(path, -1, zeros);
	g_autoptr(GByteArray) bypass = render_aac_eq(path, 0, zeros);
	g_autoptr(GByteArray) enabled = render_aac_eq(path, 1, rock);

	g_assert_cmpuint(bypass->len, ==, plain->len);
	g_assert_cmpmem(bypass->data, bypass->len, plain->data, plain->len);
	g_assert_cmpuint(enabled->len, ==, plain->len);
	g_assert_true(memcmp(enabled->data, plain->data, plain->len) != 0);
	double ratio = pcm_rms(enabled) / pcm_rms(plain);

	g_assert_cmpfloat(ratio, >, 1.1);
	g_assert_cmpfloat(ratio, <, 2.5);
}

void ffaudio_register_eq_tests(void)
{
	g_test_add_func("/ffaudio/mp3/eq-response", test_eq_response);
	g_test_add_func("/ffaudio/mp3/eq-preamp", test_eq_preamp);
	g_test_add_func("/ffaudio/mp3/eq-preset-rock", test_eq_preset_rock);
	g_test_add_func("/ffaudio/mp3/eq-presets-all", test_eq_presets_all);
	g_test_add_func("/ffaudio/mp3/eq-effect-chain", test_eq_effect_chain);
	g_test_add_func("/ffaudio/mp3/eq-channel-isolation",
			test_eq_channel_isolation);
	g_test_add_func("/ffaudio/mp3/eq-zero-band-skip",
			test_eq_zero_band_skip);
	g_test_add_func("/ffaudio/eq-db-extension", test_eq_db_extension);
	g_test_add_func("/ffaudio/aac/equalizer", test_aac_equalizer);
}
