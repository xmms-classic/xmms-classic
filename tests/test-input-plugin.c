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

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/input/titles", test_titles);
	g_test_add_func("/input/fallback", test_fallback);
	return g_test_run();
}
