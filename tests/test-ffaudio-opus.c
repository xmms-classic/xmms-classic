#include <glib/gstdio.h>
#include <string.h>
#include "audio-fixture-internal.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"

static void test_extensions_and_vorbis(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-opus-extensions");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 440.0);

	audio_fixture_begin_case(ctx, "extensions");
	g_autofree gchar *opus = ffaudio_fixture_encode_opus(
		ctx, &spec, "track.opus", ffaudio_fixture_tags, &error);
	g_assert_no_error(error);
	g_assert_nonnull(opus);
	g_autofree gchar *data = NULL;
	gsize length = 0;

	gboolean read = g_file_get_contents(opus, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	g_autofree gchar *copy_ogg = g_build_filename(
		audio_fixture_case_dir(ctx), "track.ogg", NULL);
	g_autofree gchar *copy_oga = g_build_filename(
		audio_fixture_case_dir(ctx), "track.oga", NULL);
	gboolean written = g_file_set_contents(copy_ogg, data, length, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	written = g_file_set_contents(copy_oga, data, length, &error);
	g_assert_true(written);
	g_assert_no_error(error);
	g_autofree gchar *vorbis = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "vorbis.oga", NULL, &error);
	g_assert_no_error(error);
	g_autofree gchar *vorbis_opus = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "vorbis.opus", NULL, &error);
	g_assert_no_error(error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	const char *paths[] = { opus, copy_ogg, copy_oga };
	guint first_len = 0;
	GByteArray *first_pcm = NULL;

	for (gsize i = 0; i < G_N_ELEMENTS(paths); i++)
	{
		g_autofree gchar *title = NULL;
		int duration = -1;

		g_assert_true(plugin->is_our_file(paths[i]));
		plugin->get_song_info(paths[i], &title, &duration);
		g_assert_cmpstr(title, ==, "Trio - Rain");
		g_assert_cmpint(duration, ==, 1000);
		g_byte_array_set_size(audio.pcm, 0);
		g_byte_array_set_size(audio.vis, 0);
		plugin->play_file(paths[i]);
		g_assert_cmpint(input_harness_wait_end(), ==, -1);
		plugin->stop();
		g_assert_cmpint(audio.format, ==, FMT_S16_NE);
		g_assert_cmpint(audio.rate, ==, 48000);
		g_assert_cmpint(audio.channels, ==, 1);
		g_assert_cmpint(audio.length, ==, 1000);
		g_assert_cmpuint(audio.pcm->len, ==, 48000 * sizeof(gint16));
		if (!first_pcm)
		{
			first_len = audio.pcm->len;
			first_pcm = g_byte_array_new();
			g_byte_array_append(first_pcm, audio.pcm->data,
					    audio.pcm->len);
		}
		else
		{
			g_assert_cmpuint(audio.pcm->len, ==, first_len);
			g_assert_cmpmem(audio.pcm->data, audio.pcm->len,
					first_pcm->data, first_len);
		}
	}
	g_byte_array_unref(first_pcm);
	g_autofree gchar *vorbis_title = NULL;
	int vorbis_length = -1;

	g_assert_true(plugin->is_our_file(vorbis));
	g_assert_true(plugin->is_our_file(vorbis_opus));
	plugin->get_song_info(vorbis_opus, &vorbis_title, &vorbis_length);
	g_assert_cmpstr(vorbis_title, ==, "Trio - Rain");
	g_assert_cmpint(vorbis_length, ==, 1000);
	input_harness_close();
}

static void check_stream(guint channels)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-opus-stream");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, channels == 1 ? "mono" : "stereo");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, channels,
						       440.0);
	g_autofree gchar *path = ffaudio_fixture_encode_opus(
		ctx, &spec, channels == 1 ? "mono.opus" : "stereo.opus",
		ffaudio_fixture_flac_tags, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	AudioFixtureDecoded reference = { 0 };
	g_assert_true(audio_fixture_decode(ctx, path, &reference, &error));
	g_assert_no_error(error);
	g_assert_cmpuint(reference.frames, ==, 48000);
	g_autofree gchar *title = NULL;
	int duration = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &duration);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(duration, ==, 1000);
	input_harness_set_format("%a - %p - %t");
	g_clear_pointer(&title, g_free);
	plugin->get_song_info(path, &title, &duration);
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
	g_assert_cmpint(audio.length, ==, 1000);
	g_assert_cmpint(audio.bitrate, >, 0);
	g_assert_cmpint(audio.frequency, ==, 48000);
	g_assert_cmpint(audio.info_channels, ==, channels);
	g_assert_cmpuint(audio.pcm->len, ==, reference.pcm->len);
	ffaudio_assert_close(audio.pcm->data, audio.pcm->len,
			     reference.pcm->data, reference.pcm->len);
	g_assert_cmpuint(audio.vis->len, ==, audio.pcm->len);
	g_assert_cmpmem(audio.vis->data, audio.vis->len,
			audio.pcm->data, audio.pcm->len);
	g_assert_cmpint(audio.vis_time, >, 900);
	g_assert_cmpint(audio.vis_time, <=, 1000);
	audio_fixture_decoded_clear(&reference);
	input_harness_close();
}

static void test_mono(void)
{
	check_stream(1);
}

static void test_stereo(void)
{
	check_stream(2);
}

static void test_transport(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-opus-transport");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 3 * 48000, 1,
						       440.0);

	audio_fixture_begin_case(ctx, "transport");
	g_autofree gchar *path = ffaudio_fixture_encode_opus(
		ctx, &spec, "transport.opus", ffaudio_fixture_tags, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_set_capacity(&audio, 0);
	input_harness_set_busy(&audio, TRUE);
	plugin->play_file(path);
	input_harness_wait_for(&audio.polls, 2, "Opus backpressure");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	plugin->seek(2);
	plugin->seek(1);
	input_harness_wait_flush(&audio, 1000, "Opus seek to one second");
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
			g_error("Opus output never reached the end of the track");
		g_usleep(1000);
	}
	gboolean draining = g_atomic_int_get(&audio.draining);

	g_assert_true(draining);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpuint(audio.pcm->len, >=, 2 * 48000 * sizeof(gint16));
	g_assert_cmpuint(audio.vis->len, ==, audio.pcm->len);
	g_assert_cmpint(audio.vis_time, >, 2900);
	input_harness_set_capacity(&audio, 0);
	g_atomic_int_set(&audio.polls, 0);
	plugin->seek(0);
	input_harness_wait_for(&audio.polls, 1, "Opus restart after EOF");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.flush_time, ==, 0);
	input_harness_close();
}

static void test_title_fallback(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-opus-fallback");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 14928, 1, 440.0);

	audio_fixture_begin_case(ctx, "fallback");
	g_autofree gchar *path = ffaudio_fixture_encode_opus(
		ctx, &spec, "plain.opus", NULL, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autofree gchar *title = NULL;
	int duration = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &duration);
	g_assert_cmpstr(title, ==, "plain.opus");
	g_assert_cmpint(duration, ==, 311);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpstr(audio.title, ==, "plain.opus");
	g_assert_cmpint(audio.length, ==, 311);
	g_assert_cmpuint(audio.pcm->len, ==, 14928 * sizeof(gint16));
	input_harness_close();
}

void ffaudio_register_opus_tests(void)
{
	g_test_add_func("/ffaudio/opus/extensions-vorbis",
			test_extensions_and_vorbis);
	g_test_add_func("/ffaudio/opus/mono", test_mono);
	g_test_add_func("/ffaudio/opus/stereo", test_stereo);
	g_test_add_func("/ffaudio/opus/transport", test_transport);
	g_test_add_func("/ffaudio/opus/title-fallback", test_title_fallback);
}
