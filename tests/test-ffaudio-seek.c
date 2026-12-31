#include "audio-fixture-internal.h"
#include "input-harness.h"

typedef struct
{
	const char *name;
	const char *encoder;
	const char *options;
	const char *label;
} SeekFormat;

static void check_unknown_duration_seek(const SeekFormat *format)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-unknown-duration-seek");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, format->name);
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 3 * 48000, 1,
						       440.0);
	g_autofree gchar *path = audio_fixture_encode_custom(
		ctx, &spec, format->name, format->encoder, format->options,
		NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autofree gchar *title = NULL;
	int length = 0;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpint(length, ==, -1);
	input_harness_set_capacity(&audio, 0);
	input_harness_set_busy(&audio, TRUE);
	plugin->play_file(path);
	input_harness_wait_for(&audio.polls, 2, format->label);
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	plugin->seek(2);
	plugin->seek(1);
	input_harness_wait_flush(&audio, 1000, format->label);
	g_assert_cmpint(plugin->get_time(), ==, 1000);
	input_harness_set_capacity(&audio, 1024 * 1024);
	plugin->pause(FALSE);
	g_assert_false(audio.paused);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpint(audio.length, ==, -1);
	g_assert_cmpuint(audio.pcm->len / sizeof(gint16), >=, 2 * 48000);
	g_assert_cmpuint(audio.vis->len, ==, audio.pcm->len);
	plugin->stop();
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	input_harness_close();
}

static void test_adts_seek(void)
{
	static const SeekFormat format = {
		.name = "seek.aac",
		.encoder = "aac",
		.options = "-ac 1 -c:a aac -f adts",
		.label = "ADTS seek to one second",
	};

	check_unknown_duration_seek(&format);
}

static void test_ac3_seek(void)
{
	static const SeekFormat format = {
		.name = "seek.ac3",
		.encoder = "ac3",
		.options = "-ac 1 -c:a ac3 -f ac3",
		.label = "AC-3 seek to one second",
	};

	check_unknown_duration_seek(&format);
}

static void test_eac3_seek(void)
{
	static const SeekFormat format = {
		.name = "seek.eac3",
		.encoder = "eac3",
		.options = "-ac 1 -c:a eac3 -f eac3",
		.label = "E-AC-3 seek to one second",
	};

	check_unknown_duration_seek(&format);
}

void ffaudio_register_seek_tests(void)
{
	g_test_add_func("/ffaudio/seek/adts", test_adts_seek);
	g_test_add_func("/ffaudio/seek/ac3", test_ac3_seek);
	g_test_add_func("/ffaudio/seek/eac3", test_eac3_seek);
}
