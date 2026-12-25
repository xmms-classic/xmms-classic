#include <glib/gstdio.h>
#include <unistd.h>
#include "audio-fixture-internal.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"

static const gint32 flac24_source[] = {
	G_MININT32, -2147483392, -98560, -65536, -33024, -32512,
	0, 32512, 33024, 65536, 98560, 2147483392,
};

static const gint16 flac24_expected[] = {
	-32768, -32768, -2, -1, -1, 0, 0, 0, 1, 1, 2, 32767,
};

static void check_exact(guint channels)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-flac-exact");
	GError *error = NULL;
	const guint frames = 14928;

	audio_fixture_begin_case(ctx, channels == 1 ? "mono" : "stereo");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, channels, 440.0);
	g_autofree gchar *path = ffaudio_fixture_encode_flac(
		ctx, &spec, channels == 1 ? "mono.flac" : "stereo.flac",
		ffaudio_fixture_flac_tags, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	gsize expected_bytes = 0;
	g_autofree gint16 *expected = audio_fixture_render_pcm(&spec, &expected_bytes);
	g_autofree gchar *title = NULL;
	int length = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, ==, 311);
	g_clear_pointer(&title, g_free);
	input_harness_set_format("%a - %p - %t");
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "Weather - Trio - Rain");

	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	input_harness_set_format(NULL);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.format, ==, FMT_S16_NE);
	g_assert_cmpint(audio.rate, ==, 48000);
	g_assert_cmpint(audio.channels, ==, channels);
	g_assert_cmpstr(audio.title, ==, "Weather - Trio - Rain");
	g_assert_cmpint(audio.length, ==, 311);
	g_assert_cmpint(audio.bitrate, >, 0);
	g_assert_cmpint(audio.frequency, ==, 48000);
	g_assert_cmpint(audio.info_channels, ==, channels);
	g_assert_cmpuint(audio.pcm->len, ==, expected_bytes);
	g_assert_cmpmem(audio.pcm->data, audio.pcm->len, expected, expected_bytes);
	g_assert_cmpuint(audio.vis->len, ==, audio.pcm->len);
	g_assert_cmpmem(audio.vis->data, audio.vis->len,
			audio.pcm->data, audio.pcm->len);
	g_assert_cmpint(audio.vis_time, >, 0);
	g_assert_cmpint(audio.vis_time, <=, 311);
	input_harness_close();
}

static void test_exact_mono(void)
{
	check_exact(1);
}

static void test_exact_stereo(void)
{
	check_exact(2);
}

static void check_transport(guint channels)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-flac-transport");
	GError *error = NULL;
	const guint frames = 3 * 48000;

	audio_fixture_begin_case(ctx, channels == 1 ? "mono" : "stereo");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, channels, 440.0);
	g_autofree gchar *path = ffaudio_fixture_encode_flac(
		ctx, &spec, "transport.flac", ffaudio_fixture_flac_tags, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	gsize expected_bytes = 0;
	g_autofree gint16 *expected = audio_fixture_render_pcm(&spec, &expected_bytes);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_set_capacity(&audio, 0);
	input_harness_set_busy(&audio, TRUE);
	plugin->play_file(path);
	input_harness_wait_for(&audio.polls, 2, "FLAC backpressure");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	plugin->seek(2);
	plugin->seek(1);
	input_harness_wait_flush(&audio, 1000, "FLAC seek to one second");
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
			g_error("FLAC output never reached the end of the track");
		g_usleep(1000);
	}
	gboolean draining = g_atomic_int_get(&audio.draining);

	g_assert_true(draining);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);

	gsize tail_bytes = expected_bytes - 48000 * channels * sizeof(gint16);
	g_assert_cmpuint(audio.pcm->len, ==, tail_bytes);
	g_assert_cmpmem(audio.pcm->data, audio.pcm->len,
			expected + 48000 * channels, tail_bytes);
	g_assert_cmpuint(audio.vis->len, ==, audio.pcm->len);
	g_assert_cmpmem(audio.vis->data, audio.vis->len,
			audio.pcm->data, audio.pcm->len);
	g_assert_cmpint(audio.vis_time, >, 2900);

	input_harness_set_capacity(&audio, 0);
	g_atomic_int_set(&audio.polls, 0);
	plugin->seek(0);
	input_harness_wait_for(&audio.polls, 1, "FLAC restart after EOF");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_true(audio.opened_on_caller);
	g_assert_true(audio.informed_on_caller);
	g_assert_cmpint(audio.info_calls, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.format, ==, FMT_S16_NE);
	g_assert_cmpint(audio.rate, ==, 48000);
	g_assert_cmpint(audio.channels, ==, channels);
	g_assert_cmpstr(audio.title, ==, "Trio - Rain");
	g_assert_cmpint(audio.length, ==, 3000);
	g_assert_cmpint(audio.bitrate, >, 0);
	g_assert_cmpint(audio.frequency, ==, 48000);
	g_assert_cmpint(audio.info_channels, ==, channels);
	g_assert_cmpint(audio.flush_time, ==, 0);
	input_harness_close();
}

static void test_transport_mono(void)
{
	check_transport(1);
}

static void test_transport_stereo(void)
{
	check_transport(2);
}

static gchar *fixture_flac24(AudioFixtureContext *ctx)
{
	GError *error = NULL;
	guint8 raw[sizeof flac24_source];

	audio_fixture_begin_case(ctx, "rounding-24");
	for (guint i = 0; i < G_N_ELEMENTS(flac24_source); i++)
	{
		guint32 sample = GUINT32_TO_LE((guint32) flac24_source[i]);

		memcpy(raw + i * sizeof sample, &sample, sizeof sample);
	}
	g_autofree gchar *raw_path = g_build_filename(
		audio_fixture_case_dir(ctx), "rounding.s32le", NULL);
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), "rounding.flac", NULL);
	gboolean written = g_file_set_contents(raw_path, (const gchar *) raw,
					      sizeof raw, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	g_assert_true(audio_fixture_require_encoder(ctx, "flac", &error));
	g_assert_no_error(error);
	gchar *encode_argv[] = {
		"ffmpeg", "-nostdin", "-loglevel", "error", "-y",
		"-f", "s32le", "-ar", "48000", "-ac", "1", "-i", raw_path,
		"-c:a", "flac", "-sample_fmt", "s32", "-bits_per_raw_sample", "24",
		"-f", "flac", path, NULL
	};
	g_assert_true(audio_fixture_run_command(encode_argv, NULL, NULL, &error));
	g_assert_no_error(error);
	g_assert_cmpint(g_remove(raw_path), ==, 0);

	g_autofree gchar *ffprobe = g_find_program_in_path("ffprobe");
	g_assert_nonnull(ffprobe);
	gchar *probe = NULL;
	gsize probe_length = 0;
	gchar *probe_argv[] = {
		ffprobe, "-v", "error", "-select_streams", "a:0",
		"-show_entries", "stream=bits_per_raw_sample", "-of", "csv=p=0",
		path, NULL
	};
	g_assert_true(audio_fixture_run_command(probe_argv, &probe, &probe_length,
						&error));
	g_assert_no_error(error);
	g_strstrip(probe);
	g_assert_cmpstr(probe, ==, "24");
	g_free(probe);
	return g_strdup(path);
}

static void test_rounding_24(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-flac-rounding");
	g_autofree gchar *path = fixture_flac24(ctx);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpint(audio.format, ==, FMT_S16_NE);
	g_assert_cmpint(audio.rate, ==, 48000);
	g_assert_cmpint(audio.channels, ==, 1);
	g_assert_cmpuint(audio.pcm->len, ==, sizeof flac24_expected);
	for (guint i = 0; i < G_N_ELEMENTS(flac24_expected); i++)
		g_assert_cmpint(((const gint16 *) audio.pcm->data)[i], ==,
				flac24_expected[i]);
	input_harness_close();
}

static void test_large_metadata(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-flac-large-metadata");
	GError *error = NULL;
	const guint frames = 14928;
	g_autofree gchar *large = g_malloc(100001);

	memset(large, 'x', 100000);
	large[100000] = '\0';
	g_autofree gchar *tags = g_strdup_printf(
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata comment=%s -metadata album=%s -metadata genre=%s",
		large, large, large);
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);

	audio_fixture_begin_case(ctx, "large-metadata");
	g_autofree gchar *path = ffaudio_fixture_encode_flac(ctx, &spec, "large.flac", tags, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	GStatBuf st;
	g_assert_cmpint(g_stat(path, &st), ==, 0);
	g_assert_cmpint(st.st_size, >, 256 * 1024);
	g_autofree gchar *title = NULL;
	int length = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, ==, 311);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpuint(audio.pcm->len, ==, frames * sizeof(gint16));
	input_harness_close();
}

static void test_wrong_extension(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-flac-wrong-extension");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 14928, 1, 440.0);

	audio_fixture_begin_case(ctx, "wrong-extension");
	g_autofree gchar *path = ffaudio_fixture_encode_flac(
		ctx, &spec, "misleading.wav", ffaudio_fixture_flac_tags, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autofree gchar *title = NULL;
	int length = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, ==, 311);
	input_harness_close();
}

static void test_title_fallback(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-flac-fallback");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 14928, 1, 440.0);

	audio_fixture_begin_case(ctx, "fallback");
	g_autofree gchar *path = ffaudio_fixture_encode_flac(ctx, &spec, "plain.flac", NULL, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autofree gchar *title = NULL;
	int length = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "plain.flac");
	g_assert_cmpint(length, ==, 311);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpstr(audio.title, ==, "plain.flac");
	g_assert_cmpint(audio.length, ==, 311);
	input_harness_close();
}

static void test_drain(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-flac-drain");
	GError *error = NULL;
	const guint frames = 14928;
	const gint buffer_bytes = 48000 * 2 * 500 / 1000;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);

	audio_fixture_begin_case(ctx, "drain");
	g_autofree gchar *path = ffaudio_fixture_encode_flac(ctx, &spec, "drain.flac", NULL, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_start_drain_clock(&audio, buffer_bytes, 5);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.drain_time_ms, >=, 311);
	g_assert_cmpuint(audio.pcm->len, ==, frames * 2);
	g_assert_cmpuint(audio.pcm->len, <=, buffer_bytes);
	plugin->stop();
	input_harness_close();
}

static void test_output_error(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-flac-output-error");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 14928, 1, 440.0);

	audio_fixture_begin_case(ctx, "output-error");
	g_autofree gchar *path = ffaudio_fixture_encode_flac(ctx, &spec, "error.flac", NULL, &error);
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

static void reject_encoded(AudioFixtureContext *ctx, InputPlugin *plugin,
			   const AudioFixturePcm *spec, const char *name,
			   const char *encoder, const char *options)
{
	GError *error = NULL;
	g_autofree gchar *path = audio_fixture_encode_custom(
		ctx, spec, name, encoder, options, NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	ffaudio_fixture_reject(plugin, path);
}

static void test_reject(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-flac-reject");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 14928, 1, 440.0);

	audio_fixture_begin_case(ctx, "reject");
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	reject_encoded(ctx, plugin, &spec, "unrelated.flac", "ac3",
		       "-c:a ac3 -f mp4");
	reject_encoded(ctx, plugin, &spec, "ogg.flac", "flac",
		       "-c:a flac -f ogg -strict -2");
	reject_encoded(ctx, plugin, &spec, "multichannel.flac", "flac",
		       "-ac 3 -c:a flac -f flac");
	g_autofree gchar *valid = ffaudio_fixture_encode_flac(ctx, &spec, "valid.flac", NULL, &error);
	g_assert_no_error(error);
	g_assert_nonnull(valid);
	g_autofree gchar *data = NULL;
	gsize length = 0;
	gboolean read = g_file_get_contents(valid, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	g_assert_cmpuint(length, >, 64);
	g_autofree gchar *broken = g_build_filename(
		audio_fixture_case_dir(ctx), "broken.flac", NULL);
	gboolean written = g_file_set_contents(broken, data, 64, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	ffaudio_fixture_reject(plugin, broken);
	g_assert_true(plugin->is_our_file((char *)"https://example.invalid/audio.flac"));
	ffaudio_fixture_reject(plugin, "file:///example.invalid/audio.flac");
	g_assert_cmpint(audio.opens, ==, 0);
	g_assert_cmpint(audio.info_calls, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	input_harness_close();
}

void ffaudio_register_flac_tests(void)
{
	g_test_add_func("/ffaudio/flac/exact-mono", test_exact_mono);
	g_test_add_func("/ffaudio/flac/exact-stereo", test_exact_stereo);
	g_test_add_func("/ffaudio/flac/transport-mono", test_transport_mono);
	g_test_add_func("/ffaudio/flac/transport-stereo", test_transport_stereo);
	g_test_add_func("/ffaudio/flac/rounding-24", test_rounding_24);
	g_test_add_func("/ffaudio/flac/large-metadata", test_large_metadata);
	g_test_add_func("/ffaudio/flac/wrong-extension", test_wrong_extension);
	g_test_add_func("/ffaudio/flac/title-fallback", test_title_fallback);
	g_test_add_func("/ffaudio/flac/drain", test_drain);
	g_test_add_func("/ffaudio/flac/output-error", test_output_error);
	g_test_add_func("/ffaudio/flac/reject", test_reject);
}
