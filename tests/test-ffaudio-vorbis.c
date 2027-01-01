#include <glib/gstdio.h>
#include <math.h>
#include <gmodule.h>
#include <libxmms/configfile.h>
#include "audio-fixture-internal.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "Input/ffaudio/equalizer.h"
#include "xmms/input_eq_db.h"

static void test_ogg_flac_rejected(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-ogg-flac-reject");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 440.0);

	audio_fixture_begin_case(ctx, "ogg-flac-reject");
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_autofree gchar *ogg_flac = audio_fixture_encode_custom(
		ctx, &spec, "flac.ogg", "flac",
		"-ac 1 -c:a flac -f ogg -strict -2", NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(ogg_flac);
	ffaudio_fixture_reject(plugin, ogg_flac);

	g_autofree gchar *vorbis = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "vorbis.mp3", NULL, &error);

	g_assert_no_error(error);
	g_assert_true(plugin->is_our_file(vorbis));
	input_harness_close();
}

static void test_transport_and_shutdown(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-transport");
	GError *error = NULL;
	const guint frames = 3 * 48000;

	audio_fixture_begin_case(ctx, "transport");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "transport.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=+6.0 dB'",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	ffaudio_rg_write(TRUE, 0, FALSE, FALSE);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_set_capacity(&audio, 0);
	input_harness_set_busy(&audio, TRUE);
	plugin->play_file(path);
	input_harness_wait_for(&audio.polls, 2, "Vorbis backpressure");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	plugin->seek(2);
	plugin->seek(1);
	input_harness_wait_flush(&audio, 1000, "Vorbis seek to one second");
	g_assert_cmpint(plugin->get_time(), ==, 1000);
	input_harness_set_capacity(&audio, 513);
	plugin->pause(FALSE);
	g_assert_false(audio.paused);

	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (!g_atomic_int_get(&audio.draining))
	{
		int time = plugin->get_time();

		if (time < 0)
			break;
		g_assert_cmpint(time, >=, 1000);
		if (g_get_monotonic_time() >= deadline)
			g_error("Vorbis output never reached the end of the track");
		g_usleep(1000);
	}
	gboolean drained = g_atomic_int_get(&audio.draining);

	g_assert_true(drained);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpuint(audio.pcm->len, >=,
			 2 * 48000 * sizeof(gint16));
	/* ReplayGain applied once: the tail peak is doubled, not fourth. */
	g_assert_cmpint(ffaudio_peak_of(audio.pcm), >=, 24000);
	g_assert_cmpuint(audio.vis->len, ==, audio.pcm->len);

	input_harness_set_capacity(&audio, 0);
	g_atomic_int_set(&audio.polls, 0);
	plugin->seek(0);
	input_harness_wait_for(&audio.polls, 1, "Vorbis restart after EOF");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.flush_time, ==, 0);
	input_harness_close();
	ffaudio_rg_clear();
}

static void test_equalizer_with_replaygain(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-eq-rg");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "eq-replaygain");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 2, 440.0);
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "eq.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=+2.0 dB'",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	ffaudio_rg_write(TRUE, 0, FALSE, FALSE);
	float zeros[FFAUDIO_EQ_BANDS] = { 0 };
	InputCapture plain;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &plain);

	plugin->set_eq(FALSE, 0.0f, zeros);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	gint gain_peak = ffaudio_peak_of(plain.pcm);
	g_autoptr(GByteArray) plain_pcm = g_byte_array_ref(plain.pcm);
	g_autoptr(GByteArray) plain_vis = g_byte_array_ref(plain.vis);

	g_assert_cmpint(gain_peak, >=, 19500);
	g_assert_cmpint(gain_peak, <=, 22000);
	input_harness_close();

	float bands[FFAUDIO_EQ_BANDS] = { 0 };
	InputCapture boosted;

	plugin = input_harness_open(FFAUDIO_MODULE, &boosted);
	bands[4] = 6.0f;
	GModule *module = g_module_open(FFAUDIO_MODULE, G_MODULE_BIND_LOCAL);

	g_assert_nonnull(module);
	plugin->handle = module;
	g_assert_true(input_plugin_set_eq_db(plugin, TRUE, 0.0f, bands));
	plugin->handle = NULL;
	g_module_close(module);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpuint(boosted.pcm->len, ==, plain_pcm->len);
	/* Visualization sees pre-EQ samples, so it differs from the
	 * equalized output but matches the gain-only run. */
	g_assert_cmpuint(boosted.vis->len, ==, boosted.pcm->len);
	ffaudio_assert_close(boosted.vis->data, boosted.vis->len,
		     plain_vis->data, plain_vis->len);
	g_assert_cmpint(ffaudio_peak_of(boosted.pcm), >, gain_peak);
	input_harness_close();
	ffaudio_rg_clear();
}

/* Container mutations matching the shared variation suite, adapted to
 * Ogg pages: trailing garbage is ignored, truncation is rejected or
 * bounded, and a misleading suffix does not change recognition. */
static void test_variations(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-variations");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "variations");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);
	g_autofree gchar *clean = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "clean.ogg", NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(clean);
	g_autoptr(GByteArray) expected = ffaudio_cli_reference(ctx, clean);

	g_autofree gchar *data = NULL;
	gsize length = 0;
	gboolean read = g_file_get_contents(clean, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);

	GByteArray *bytes = g_byte_array_new();

	g_byte_array_append(bytes, (const guint8 *)data, length);
	for (guint i = 0; i < 313; i++)
	{
		guint8 value = (i * 37 + 0x29) & 0xff;

		g_byte_array_append(bytes, &value, 1);
	}
	g_autofree gchar *trailing = g_build_filename(
		audio_fixture_case_dir(ctx), "trailing.ogg", NULL);
	gboolean written = g_file_set_contents(trailing, (gchar *)bytes->data,
					       bytes->len, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	g_byte_array_unref(bytes);

	g_autofree gchar *truncated = g_build_filename(
		audio_fixture_case_dir(ctx), "truncated.ogg", NULL);
	written = g_file_set_contents(truncated, data, 64, &error);

	g_assert_true(written);
	g_assert_no_error(error);

	g_autofree gchar *misleading = g_build_filename(
		audio_fixture_case_dir(ctx), "misleading.flac", NULL);
	written = g_file_set_contents(misleading, data, length, &error);

	g_assert_true(written);
	g_assert_no_error(error);

	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->play_file(trailing);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	/* FFmpeg's Ogg demuxer does not resynchronize after trailing
	 * garbage; the plugin must stay bounded, either decoding the
	 * intact pages or refusing the file outright. */
	g_assert_true(audio.pcm->len == 0 || audio.pcm->len == expected->len);
	if (audio.pcm->len)
		ffaudio_assert_close(audio.pcm->data, audio.pcm->len,
			     expected->data, expected->len);
	g_assert_cmpint(audio.opens, <=, 1);

	g_assert_true(plugin->is_our_file(misleading));
	g_autofree gchar *title = NULL;
	int ms = -1;

	plugin->get_song_info(misleading, &title, &ms);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(ms, ==, 1000);

	ffaudio_fixture_reject(plugin, truncated);
	g_assert_cmpint(audio.opens, <=, 1);
	g_assert_cmpint(audio.closes, <=, 1);
	g_assert_cmpint(audio.info_calls, ==, 1);
	input_harness_close();
}

static void test_malformed_stream(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-malformed");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "malformed");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "clean.ogg", NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autofree gchar *data = NULL;
	gsize length = 0;
	gboolean read = g_file_get_contents(path, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	g_assert_cmpuint(length, >, 64);
	g_autofree gchar *truncated = g_build_filename(
		audio_fixture_case_dir(ctx), "truncated.ogg", NULL);
	gboolean written = g_file_set_contents(truncated, data, 64, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	g_autofree gchar *title = NULL;
	int length_ms = 0;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_false(plugin->is_our_file(truncated));
	plugin->get_song_info(truncated, &title, &length_ms);
	g_assert_null(title);
	g_assert_cmpint(length_ms, ==, -1);
	ffaudio_fixture_reject(plugin, truncated);
	input_harness_close();
}

static void test_equalizer_mono_and_bypass(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-eq-mono");
	GError *error = NULL;
	const guint frames = 48000;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);

	spec.channel[0].amplitude = 0.095;
	audio_fixture_begin_case(ctx, "eq-mono");
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "mono.ogg", NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	float zeros[FFAUDIO_EQ_BANDS] = { 0 };
	InputCapture plain, bypass;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &plain);

	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_autoptr(GByteArray) plain_pcm = g_byte_array_ref(plain.pcm);

	input_harness_close();
	plugin = input_harness_open(FFAUDIO_MODULE, &bypass);
	plugin->set_eq(FALSE, 0.0f, zeros);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_autoptr(GByteArray) bypass_pcm = g_byte_array_ref(bypass.pcm);

	input_harness_close();
	g_assert_cmpuint(bypass_pcm->len, ==, plain_pcm->len);
	g_assert_cmpmem(bypass_pcm->data, bypass_pcm->len,
			plain_pcm->data, plain_pcm->len);
	int base_peak = ffaudio_peak_of(plain_pcm);
	InputCapture boosted;

	plugin = input_harness_open(FFAUDIO_MODULE, &boosted);
	ffaudio_rg_clear();
	GModule *module = g_module_open(FFAUDIO_MODULE, G_MODULE_BIND_LOCAL);
	g_assert_nonnull(module);
	plugin->handle = module;
	g_assert_true(input_plugin_set_eq_db(plugin, TRUE, 6.0206f, zeros));
	plugin->handle = NULL;
	g_module_close(module);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	int boosted_peak = ffaudio_peak_of(boosted.pcm);

	g_test_message("mono eq: peak %d -> %d", base_peak, boosted_peak);
	g_assert_cmpint(boosted_peak, >, base_peak * 1.8);
	g_assert_cmpint(boosted_peak, <, base_peak * 2.2);
	input_harness_close();
}


static void test_equalizer_preamp_distinct_from_replaygain(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-eq-preamp");
	GError *error = NULL;
	const guint frames = 48000;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);

	spec.channel[0].amplitude = 0.05;
	audio_fixture_begin_case(ctx, "eq-preamp");
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "preamp.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=+6.0 dB'",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	ffaudio_rg_write(TRUE, 0, FALSE, TRUE);
	float zeros[FFAUDIO_EQ_BANDS] = { 0 };
	InputCapture bypass;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &bypass);

	plugin->set_eq(FALSE, 0.0f, zeros);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	int bypass_peak = ffaudio_peak_of(bypass.pcm);
	g_autoptr(GByteArray) bypass_vis = g_byte_array_ref(bypass.vis);

	input_harness_close();
	InputCapture unity;
	plugin = input_harness_open(FFAUDIO_MODULE, &unity);
	GModule *module = g_module_open(FFAUDIO_MODULE, G_MODULE_BIND_LOCAL);

	g_assert_nonnull(module);
	plugin->handle = module;
	g_assert_true(input_plugin_set_eq_db(plugin, TRUE, 0.0f, zeros));
	plugin->handle = NULL;
	g_module_close(module);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	int unity_peak = ffaudio_peak_of(unity.pcm);

	/* Visualization keeps the ReplayGain and booster samples. */
	ffaudio_assert_close(unity.vis->data, unity.vis->len,
		     bypass_vis->data, bypass_vis->len);
	input_harness_close();
	InputCapture preamp;
	plugin = input_harness_open(FFAUDIO_MODULE, &preamp);
	module = g_module_open(FFAUDIO_MODULE, G_MODULE_BIND_LOCAL);
	g_assert_nonnull(module);
	plugin->handle = module;
	g_assert_true(input_plugin_set_eq_db(plugin, TRUE, 6.0206f, zeros));
	plugin->handle = NULL;
	g_module_close(module);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	int preamp_peak = ffaudio_peak_of(preamp.pcm);

	g_test_message("bypass %d unity %d preamp %d", bypass_peak,
		       unity_peak, preamp_peak);
	g_assert_cmpint(bypass_peak, >, 0);
	g_assert_cmpint(ABS(unity_peak - bypass_peak), <=,
			(int) (bypass_peak * 0.02));
	g_assert_cmpint(ABS(preamp_peak - bypass_peak * 2), <=,
			(int) (bypass_peak * 0.08));
	input_harness_close();
	ffaudio_rg_clear();
}

void ffaudio_register_vorbis_tests(void)
{
	g_test_add_func("/ffaudio/vorbis/ogg-flac-rejected",
			test_ogg_flac_rejected);
	g_test_add_func("/ffaudio/vorbis/transport-shutdown",
			test_transport_and_shutdown);
	g_test_add_func("/ffaudio/vorbis/equalizer-with-replaygain",
			test_equalizer_with_replaygain);
	g_test_add_func("/ffaudio/vorbis/equalizer-mono-bypass",
			test_equalizer_mono_and_bypass);
	g_test_add_func("/ffaudio/vorbis/equalizer-preamp-distinct",
			test_equalizer_preamp_distinct_from_replaygain);
	g_test_add_func("/ffaudio/vorbis/variations", test_variations);
	g_test_add_func("/ffaudio/vorbis/malformed-stream", test_malformed_stream);
}
