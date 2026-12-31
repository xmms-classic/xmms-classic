#include <glib/gstdio.h>
#include <string.h>
#include "Input/ffmpeg/probe.h"
#include "Input/ffaudio/policy.h"
#include "asf-fixture.h"
#include "audio-fixture-internal.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "test-ffaudio-wma.h"

gchar *ffaudio_wma_make(AudioFixtureContext *ctx, const char *name,
		       const char *codec, guint frames, guint channels,
		       const char *tags, GError **error)
{
	const FfAudioFixtureFormat *format = ffaudio_fixture_format(codec, "asf");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, channels,
						       440.0);

	g_assert_nonnull(format);
	g_autofree gchar *filename = g_strdup_printf("%s.wma", name);

	return ffaudio_fixture_generate(format, ctx, &spec, channels, filename,
					tags, error);
}

gchar *ffaudio_wma_read_bytes(const char *path, GByteArray **bytes)
{
	GError *error = NULL;
	g_autofree gchar *data = NULL;
	gsize length = 0;
	gboolean read = g_file_get_contents(path, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	*bytes = g_byte_array_new();
	g_byte_array_append(*bytes, (const guint8 *) data, length);
	return g_strdup(path);
}

gchar *ffaudio_wma_save_bytes(AudioFixtureContext *ctx, const char *name,
			 GByteArray *bytes)
{
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), name, NULL);

	gboolean written = g_file_set_contents(
		path, (const gchar *) bytes->data, bytes->len, NULL);

	g_assert_true(written);
	return g_steal_pointer(&path);
}

static void check_playback(const char *codec, guint channels)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-wma-playback");
	GError *error = NULL;
	g_autofree gchar *case_name = g_strdup_printf("%s-%s", codec,
						      channels == 1 ? "mono" : "stereo");

	audio_fixture_begin_case(ctx, case_name);
	g_autofree gchar *path = ffaudio_wma_make(ctx, "playback", codec, 48000,
					  channels, ffaudio_fixture_tags, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	AudioFixtureDecoded reference = { 0 };

	g_assert_true(audio_fixture_decode(ctx, path, &reference, &error));
	g_assert_no_error(error);
	g_assert_cmpint(reference.sample_rate, ==, 48000);
	g_assert_cmpint(reference.channels, ==, (int) channels);
	g_assert_cmpuint(reference.frames, >=, 46800);
	g_assert_cmpuint(reference.frames, <=, 48000);
	g_autofree gchar *title = NULL;
	int length = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, >=, 1000);
	g_assert_cmpint(length, <=, 1050);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.format, ==, FMT_S16_NE);
	g_assert_cmpint(audio.rate, ==, 48000);
	g_assert_cmpint(audio.channels, ==, (int) channels);
	g_assert_cmpstr(audio.title, ==, "Trio - Rain");
	g_assert_cmpint(audio.length, ==, length);
	g_assert_cmpint(audio.bitrate, >, 0);
	g_assert_cmpint(audio.frequency, ==, 48000);
	g_assert_cmpint(audio.info_channels, ==, (int) channels);
	g_assert_cmpuint(audio.pcm->len, ==, reference.pcm->len);
	ffaudio_assert_close(audio.pcm->data, audio.pcm->len,
			     reference.pcm->data, reference.pcm->len);
	g_assert_cmpuint(audio.vis->len, ==, audio.pcm->len);
	g_assert_cmpmem(audio.vis->data, audio.vis->len,
			audio.pcm->data, audio.pcm->len);
	g_assert_cmpint(audio.vis_time, >, 900);
	g_assert_cmpint(audio.vis_time, <=, length);
	audio_fixture_decoded_clear(&reference);
	input_harness_close();
}

static void test_mono(void)
{
	check_playback("wmav1", 1);
	check_playback("wmav2", 1);
}

static void test_stereo(void)
{
	check_playback("wmav1", 2);
	check_playback("wmav2", 2);
}

static void test_transport(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-wma-transport");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "transport");
	g_autofree gchar *path = ffaudio_wma_make(ctx, "transport", "wmav2", 3 * 48000,
					  1, ffaudio_fixture_tags, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autofree gchar *title = NULL;
	int length = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, >=, 3000);
	g_assert_cmpint(length, <=, 3050);
	input_harness_set_capacity(&audio, 0);
	input_harness_set_busy(&audio, TRUE);
	plugin->play_file(path);
	input_harness_wait_for(&audio.polls, 2, "WMA backpressure");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	plugin->seek(2);
	plugin->seek(1);
	input_harness_wait_flush(&audio, 1000, "WMA seek to one second");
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
			g_error("WMA output never reached the end of the track");
		g_usleep(1000);
	}
	gboolean draining = g_atomic_int_get(&audio.draining);

	g_assert_true(draining);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	input_harness_set_capacity(&audio, 0);
	g_atomic_int_set(&audio.polls, 0);
	plugin->seek(0);
	input_harness_wait_for(&audio.polls, 1, "WMA restart after EOF");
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
	g_assert_cmpint(audio.channels, ==, 1);
	g_assert_cmpstr(audio.title, ==, "Trio - Rain");
	g_assert_cmpint(audio.length, ==, length);
	g_assert_cmpint(audio.bitrate, >, 0);
	g_assert_cmpint(audio.frequency, ==, 48000);
	g_assert_cmpint(audio.info_channels, ==, 1);
	input_harness_close();
}

static void test_drain(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-wma-drain");
	GError *error = NULL;
	const guint frames = 14928;
	const gint buffer_bytes = 48000 * 2 * 500 / 1000;

	audio_fixture_begin_case(ctx, "drain");
	g_autofree gchar *path = ffaudio_wma_make(ctx, "drain", "wmav2", frames, 1,
					  ffaudio_fixture_tags, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_start_drain_clock(&audio, buffer_bytes, 5);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.drain_time_ms, >=, 250);
	g_assert_cmpuint(audio.pcm->len, >, 0);
	g_assert_cmpuint(audio.pcm->len, <=, buffer_bytes);
	plugin->stop();
	input_harness_close();
}

static void test_output_error(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-wma-output-error");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "output-error");
	g_autofree gchar *path = ffaudio_wma_make(ctx, "error", "wmav2", 14928, 1,
					  NULL, &error);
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

static void test_title_fallback(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-wma-fallback");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "fallback");
	g_autofree gchar *path = ffaudio_wma_make(ctx, "plain", "wmav2", 14928, 1,
					  NULL, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autofree gchar *title = NULL;
	int length = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "plain.wma");
	g_assert_cmpint(length, >=, 300);
	g_assert_cmpint(length, <=, 350);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpstr(audio.title, ==, "plain.wma");
	g_assert_cmpint(audio.length, ==, length);
	input_harness_close();
}

void ffaudio_register_wma_case_tests(void);

void ffaudio_register_wma_tests(void)
{
	g_test_add_func("/ffaudio/wma/mono", test_mono);
	g_test_add_func("/ffaudio/wma/stereo", test_stereo);
	g_test_add_func("/ffaudio/wma/transport", test_transport);
	g_test_add_func("/ffaudio/wma/drain", test_drain);
	g_test_add_func("/ffaudio/wma/output-error", test_output_error);
	g_test_add_func("/ffaudio/wma/title-fallback", test_title_fallback);
	ffaudio_register_wma_case_tests();
}
