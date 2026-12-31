#include <glib/gstdio.h>
#include <math.h>
#include "Input/ffaudio/eq_db.h"
#include "Input/ffaudio/equalizer.h"
#include "xmms/input_eq_db.h"
#include "audio-fixture-internal.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"

static AudioFixturePcm quiet_spec(guint channels)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, channels,
						       440.0);

	spec.channel[0].amplitude = 0.1;
	return spec;
}

static gchar *write_gain_fixture(AudioFixtureContext *ctx, guint channels,
				 const char *tags, gint16 gain, GError **error)
{
	AudioFixturePcm spec = quiet_spec(channels);
	g_autofree gchar *base = g_strdup_printf("base-%u.opus", channels);
	g_autofree gchar *name = g_strdup_printf("gain-%u.opus", channels);
	g_autofree gchar *plain = ffaudio_fixture_encode_opus(
		ctx, &spec, base, tags, error);

	if (!plain)
		return NULL;
	g_autofree gchar *data = NULL;
	gsize length = 0;

	if (!g_file_get_contents(plain, &data, &length, error))
		return NULL;
	GByteArray *bytes = g_byte_array_new();

	g_byte_array_append(bytes, (const guint8 *) data, length);
	if (!ffaudio_fixture_set_opus_gain(bytes, gain))
	{
		g_byte_array_unref(bytes);
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
			    "OpusHead gain patch failed");
		return NULL;
	}
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), name, NULL);
	gboolean written = g_file_set_contents(path,
		(gchar *) bytes->data, bytes->len, error);

	g_byte_array_unref(bytes);
	if (!written)
		return NULL;
	return g_strdup(path);
}

static int play_peak(InputCapture *audio, const char *path,
		     GByteArray **pcm_out)
{
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, audio);

	plugin->play_file((char *) path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	int peak = ffaudio_peak_of(audio->pcm);

	if (pcm_out)
		*pcm_out = g_byte_array_ref(audio->pcm);
	input_harness_close();
	return peak;
}

static void assert_ratio(double actual, double expected)
{
	g_assert_cmpfloat(fabs(actual - expected), <=, 0.05);
}

static void test_header_gain_replaygain(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-opus-rg-gain");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "header-rg");
	AudioFixturePcm mono = quiet_spec(1);
	g_autofree gchar *plain = ffaudio_fixture_encode_opus(
		ctx, &mono, "plain.opus",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=+6.0 dB'", &error);
	g_assert_no_error(error);
	g_autofree gchar *gained = write_gain_fixture(
		ctx, 1, "-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=+6.0 dB'", 1536, &error);
	g_assert_no_error(error);
	g_assert_nonnull(plain);
	g_assert_nonnull(gained);
	ffaudio_rg_clear();
	InputCapture header_audio, plain_audio;
	GByteArray *header_pcm = NULL;

	ffaudio_rg_clear();
	int header_peak = play_peak(&header_audio, gained, &header_pcm);
	int plain_peak = play_peak(&plain_audio, plain, NULL);
	assert_ratio((double) header_peak / plain_peak, 1.9953);
	AudioFixtureDecoded reference = { 0 };

	g_assert_true(audio_fixture_decode(ctx, gained, &reference, &error));
	g_assert_no_error(error);
	ffaudio_assert_close(header_pcm->data, header_pcm->len,
			     reference.pcm->data, reference.pcm->len);
	audio_fixture_decoded_clear(&reference);
	ffaudio_rg_write(TRUE, 0, FALSE, FALSE);
	InputCapture rg_audio;
	GByteArray *rg_pcm = NULL;

	int rg_peak = play_peak(&rg_audio, gained, &rg_pcm);
	assert_ratio((double) rg_peak / header_peak, 1.9953);
	g_assert_cmpuint(rg_pcm->len, ==, header_pcm->len);
	g_byte_array_unref(header_pcm);
	g_byte_array_unref(rg_pcm);
	ffaudio_rg_clear();
}

static void test_eq_preamp_gain_bypass(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-opus-eq-gain");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "eq-header-rg");
	g_autofree gchar *path = write_gain_fixture(
		ctx, 2, "-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=+6.0 dB'", 1536, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	ffaudio_rg_write(TRUE, 0, FALSE, FALSE);
	float zeros[FFAUDIO_EQ_BANDS] = { 0 };
	InputCapture plain;

	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &plain);

	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	int baseline_peak = ffaudio_peak_of(plain.pcm);
	g_autoptr(GByteArray) baseline_pcm = g_byte_array_ref(plain.pcm);

	g_assert_cmpuint(plain.pcm->len, ==, 48000 * 2 * sizeof(gint16));
	input_harness_close();
	InputCapture bypass;

	plugin = input_harness_open(FFAUDIO_MODULE, &bypass);
	plugin->set_eq(FALSE, 6.0206f, zeros);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpuint(bypass.pcm->len, ==, baseline_pcm->len);
	g_assert_cmpmem(bypass.pcm->data, bypass.pcm->len,
			baseline_pcm->data, baseline_pcm->len);
	g_assert_cmpint(ffaudio_peak_of(bypass.pcm), ==, baseline_peak);
	g_autoptr(GByteArray) bypass_vis = g_byte_array_ref(bypass.vis);

	input_harness_close();
	InputCapture boosted;
	GModule *module = g_module_open(FFAUDIO_MODULE, G_MODULE_BIND_LOCAL);

	g_assert_nonnull(module);
	plugin = input_harness_open(FFAUDIO_MODULE, &boosted);
	plugin->handle = module;
	g_assert_true(input_plugin_set_eq_db(plugin, TRUE, 6.0206f, zeros));
	plugin->handle = NULL;
	g_module_close(module);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	int boosted_peak = ffaudio_peak_of(boosted.pcm);

	assert_ratio((double) boosted_peak / baseline_peak, 2.0);
	g_assert_cmpuint(boosted.pcm->len, ==, baseline_pcm->len);
	g_assert_cmpuint(boosted.vis->len, ==, bypass_vis->len);
	ffaudio_assert_close(boosted.vis->data, boosted.vis->len,
			     bypass_vis->data, bypass_vis->len);
	input_harness_close();
	ffaudio_rg_clear();
}

static void test_drain(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-opus-drain");
	GError *error = NULL;
	const guint frames = 14928;
	const gint buffer_bytes = 48000 * 2 * 500 / 1000;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);

	audio_fixture_begin_case(ctx, "drain");
	g_autofree gchar *path = ffaudio_fixture_encode_opus(
		ctx, &spec, "drain.opus", NULL, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_start_drain_clock(&audio, buffer_bytes, 5);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.drain_time_ms, >=, 311);
	g_assert_cmpuint(audio.pcm->len, ==, frames * sizeof(gint16));
	g_assert_cmpuint(audio.pcm->len, <=, buffer_bytes);
	plugin->stop();
	input_harness_close();
}

static void test_output_error(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-opus-output-error");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 14928, 1, 440.0);

	audio_fixture_begin_case(ctx, "output-error");
	g_autofree gchar *path = ffaudio_fixture_encode_opus(
		ctx, &spec, "error.opus", NULL, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	audio.fail_open = TRUE;
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -2);
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.info_calls, ==, 0);
	g_assert_cmpuint(audio.vis->len, ==, 0);
	g_assert_cmpint(audio.closes, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	input_harness_close();
}

void ffaudio_register_opus_effect_tests(void)
{
	g_test_add_func("/ffaudio/opus/header-gain-replaygain",
			test_header_gain_replaygain);
	g_test_add_func("/ffaudio/opus/eq-preamp-bypass",
			test_eq_preamp_gain_bypass);
	g_test_add_func("/ffaudio/opus/drain", test_drain);
	g_test_add_func("/ffaudio/opus/output-error", test_output_error);
}
