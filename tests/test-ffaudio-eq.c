#include <math.h>
#include <glib/gstdio.h>
#include <gmodule.h>
#include "audio-fixture-internal.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "Input/ffaudio/equalizer.h"
#include "xmms/input_eq_db.h"
#include "../Input/mpg123/mpg123.h"

PlayerInfo *mpg123_info;

static const int legacy_band_bins[FFAUDIO_EQ_BANDS] = {
	0, 4, 8, 16, 26, 78, 157, 313, 366, 418
};

static double legacy_band_db(const float *bands, float preamp, int band)
{
	static PlayerInfo info;

	mpg123_info = &info;
	mpg123_set_eq(TRUE, preamp, (float *)bands);
	return 20.0 * log10(info.eq_mul[legacy_band_bins[band]]);
}

static double probe_response(const FfEqualizer *eq, double hz)
{
	int rate = eq->rate;
	int frames = rate;
	gfloat *probe = g_new(gfloat, frames);
	double amplitude = 0.1;

	for (int i = 0; i < frames; i++)
		probe[i] = amplitude *
			   sin(2.0 * M_PI * hz * i / (double) rate);
	float *processed = g_new(float, frames);

	memcpy(processed, probe, frames * sizeof(float));
	ff_equalizer_process((FfEqualizer *) eq, processed, frames, 1);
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

static void assert_legacy_response(const FfEqualizer *eq, const float *bands,
				   float preamp, double tolerance_db)
{
	for (int i = 0; i < FFAUDIO_EQ_BANDS; i++)
	{
		double legacy_db = legacy_band_db(bands, preamp, i);
		double actual = probe_response(eq, ffaudio_eq_band_hz[i]);
		double actual_db = 20.0 * log10(actual);
		double difference = ABS(actual_db - legacy_db);

		if (difference > tolerance_db)
		{
			g_test_message("mp3-eq: band %d at %.2f Hz: %.3f dB vs legacy %.3f dB",
				       i, ffaudio_eq_band_hz[i], actual_db,
				       legacy_db);
			g_assert_cmpfloat(difference, <=, tolerance_db);
		}
	}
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
			assert_legacy_response(&eq, bands, 0.0f, 3.0);
		}
	float flat[FFAUDIO_EQ_BANDS] = { 0 };

	ff_equalizer_set(&eq, TRUE, 0.0f, flat, 48000);
	assert_legacy_response(&eq, flat, 0.0f, 0.2);
}

static void test_eq_preamp(void)
{
	FfEqualizer eq;
	/* Preamp alone must shift every band centre by the same ratio as
	 * the legacy band[i] + preamp mapping. */
	float bands[FFAUDIO_EQ_BANDS] = { 0 };

	for (float preamp = -12.0f; preamp <= 12.0f; preamp += 4.0f)
	{
		ff_equalizer_set(&eq, TRUE, preamp, bands, 44100);
		assert_legacy_response(&eq, bands, preamp, 3.0);
	}
	/* Preamp on top of raised bands, at the VBR-era rate as well. */
	float rock[FFAUDIO_EQ_BANDS] = { 8.0f, 4.8f, -5.6f, -8.0f, -3.2f,
					 4.0f, 8.8f, 11.2f, 11.2f, 11.2f };

	ff_equalizer_set(&eq, TRUE, 3.0f, rock, 44100);
	assert_legacy_response(&eq, rock, 3.0f, 4.0);
}

static void test_eq_channel_isolation(void)
{
	FfEqualizer eq;
	float bands[FFAUDIO_EQ_BANDS] = { 0 };
	float *samples = g_new0(float, 512 * 2);

	/* A 1 kHz boost at legacy +10 (6.02 dB) must not leak from a left
	 * impulse into the silent right channel across buffer boundaries. */
	bands[5] = 10.0f;
	ff_equalizer_set(&eq, TRUE, 0.0f, bands, 48000);
	samples[0] = 0.5f;
	ff_equalizer_process(&eq, samples, 256, 2);
	ff_equalizer_process(&eq, samples + 256 * 2, 256, 2);
	g_assert_cmpfloat(fabsf(samples[0]), >, 0.0f);
	for (int i = 0; i < 512; i++)
		g_assert_cmpfloat(samples[i * 2 + 1], ==, 0.0f);
	g_free(samples);
}

static void test_eq_preset_rock(void)
{
	static const float rock[FFAUDIO_EQ_BANDS] = {
		8.0f, 4.8f, -5.6f, -8.0f, -3.2f, 4.0f, 8.8f, 11.2f, 11.2f, 11.2f
	};
	FfEqualizer eq;

	ff_equalizer_set(&eq, TRUE, 0.0f, rock, 48000);
	assert_legacy_response(&eq, rock, 0.0f, 4.0);
	for (int i = 0; i < FFAUDIO_EQ_BANDS; i++)
	{
		double legacy = pow(2.0, rock[i] / 10.0);

		g_assert_cmpfloat(legacy, >, 0.0);
		g_assert_cmpfloat(legacy, <, 10.0);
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

	/* Bypass must be bit-identical to a run that never touched set_eq. */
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
		/* Neighbouring peaking bands overlap, so each centre may
		 * sit several dB off the isolated-band curve. */
		assert_legacy_response(&eq, presets[i], 0.0f, 8.0);
	}
}


static void test_eq_db_extension(void)
{
	GModule *module = g_module_open(FFAUDIO_MODULE, G_MODULE_BIND_LOCAL);
	gpointer symbol = NULL;
	InputPlugin *plugin;
	const XmmsInputEqDbV1 *ext;
	gfloat zeros[FFAUDIO_EQ_BANDS] = { 0 };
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
	g_assert_nonnull(plugin->set_eq);
	g_assert_cmpuint(ext->band_count, ==, FFAUDIO_EQ_BANDS);
	for (i = 0; i < FFAUDIO_EQ_BANDS; i++)
		g_assert_cmpfloat(ext->band_hz[i], ==,
				  ffaudio_eq_band_hz[i]);
	g_assert_true(input_plugin_set_eq_db(plugin, FALSE, 0.0f, zeros));
	plugin->set_eq(FALSE, 0.0f, zeros);
	plugin->handle = NULL;
	g_module_close(module);
}

void ffaudio_register_eq_tests(void)
{
	g_test_add_func("/ffaudio/mp3/eq-response", test_eq_response);
	g_test_add_func("/ffaudio/mp3/eq-preamp", test_eq_preamp);
	g_test_add_func("/ffaudio/mp3/eq-channel-isolation",
			test_eq_channel_isolation);
	g_test_add_func("/ffaudio/mp3/eq-preset-rock", test_eq_preset_rock);
	g_test_add_func("/ffaudio/mp3/eq-presets-all", test_eq_presets_all);
	g_test_add_func("/ffaudio/mp3/eq-effect-chain", test_eq_effect_chain);
	g_test_add_func("/ffaudio/eq-db-extension", test_eq_db_extension);
}
