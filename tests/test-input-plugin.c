#include <glib/gstdio.h>
#include "Input/input-tags.h"
#include "input-harness.h"

static void test_titles(void)
{
	const gchar *file = "/music/track.m4a";
	InputTags tags = {
		.artist = "Trio", .title = "Rain", .album = "Weather",
		.track = 3, .year = 2025, .date = "2025-04-12",
		.genre = "Jazz", .comment = "Live",
		.album_artist = "Album Artist", .disc = 2,
		.composer = "Composer",
	};
	g_autofree gchar *title = input_tags_title(&tags, file);
	g_assert_cmpstr(title, ==, "Trio - Rain");

	input_harness_set_format("%a / %02n %t / %y %d / %g / %c");
	g_autofree gchar *custom = input_tags_title(&tags, file);
	g_assert_cmpstr(custom, ==, "Weather / 03 Rain / 2025 2025-04-12 / Jazz / Live");
	input_harness_set_format(NULL);
}

static void test_fallback(void)
{
	InputTags tags = { 0 };
	const gchar *file = "/music/set.1/track.m4a";
	g_autofree gchar *title = input_tags_title(&tags, file);
	g_assert_cmpstr(title, ==, "track.m4a");

	input_harness_set_format("%F%f (%e)");
	g_autofree gchar *custom = input_tags_title(&tags, file);
	g_assert_cmpstr(custom, ==, "/music/set.1/track.m4a (m4a)");
	input_harness_set_format(NULL);
}

static void test_wav(void)
{
	/* One second of mono S16 at 8 kHz. */
	guint8 wav[44 + 16000] =
		"RIFF\xa4\x3e\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0"
		"\x40\x1f\0\0\x80\x3e\0\0\x02\0\x10\0data\x80\x3e\0\0";
	g_autofree gchar *file = g_build_filename(g_get_home_dir(), "pulse.wav", NULL);
	g_autofree gchar *title = NULL;
	GError *error = NULL;
	gint length = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(WAV_MODULE, &audio);

	wav[45] = 64;
	if (g_mkdir_with_parents(g_get_home_dir(), 0700) != 0)
		g_error("Cannot create temporary home: %s", g_get_home_dir());
	if (!g_file_set_contents(file, (gchar *)wav, sizeof wav, &error))
		g_error("Cannot write WAV fixture: %s", error->message);
	g_assert_true(plugin->is_our_file(file));
	plugin->get_song_info(file, &title, &length);
	g_assert_cmpstr(title, ==, "pulse.wav");
	g_assert_cmpint(length, ==, 1000);
	plugin->play_file(file);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();

	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.format, ==, FMT_S16_LE);
	g_assert_cmpint(audio.rate, ==, 8000);
	g_assert_cmpint(audio.channels, ==, 1);
	g_assert_cmpstr(audio.title, ==, title);
	g_assert_cmpint(audio.length, ==, length);
	g_assert_cmpint(audio.bitrate, ==, 128000);
	g_assert_cmpint(audio.frequency, ==, audio.rate);
	g_assert_cmpint(audio.info_channels, ==, audio.channels);
	g_assert_cmpmem(audio.pcm->data, audio.pcm->len, wav + 44, 16000);
	g_assert_cmpmem(audio.vis->data, audio.vis->len, wav + 44, 16000);
	g_assert_cmpint(audio.vis_time, >, 0);
	g_assert_cmpint(audio.vis_time, <, length);
	input_harness_close();
	g_assert_cmpint(g_remove(file), ==, 0);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/input/titles", test_titles);
	g_test_add_func("/input/fallback", test_fallback);
	g_test_add_func("/input/wav", test_wav);
	return g_test_run();
}
