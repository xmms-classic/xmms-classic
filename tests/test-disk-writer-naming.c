#include <glib.h>

#include "Output/disk_writer/disk_writer_naming.h"

static gchar *build_path(const gchar *filename, const gchar *title, gint pos,
			 gboolean use_suffix)
{
	return disk_writer_naming_build_path("/out", filename, title, pos,
					     use_suffix);
}

static void test_suffix_keeps_last_extension(void)
{
	gchar *path = build_path("track.flac", "Ignored", 3, TRUE);

	g_assert_cmpstr(path, ==, "/out/track.flac.wav");
	g_free(path);
}

static void test_no_suffix_strips_last_extension(void)
{
	gchar *path = build_path("track.flac", "Ignored", 3, FALSE);

	g_assert_cmpstr(path, ==, "/out/track.wav");
	g_free(path);
}

static void test_filename_uses_only_its_basename(void)
{
	gchar *path = build_path("/music/album/track.mp3", NULL, 0, FALSE);

	g_assert_cmpstr(path, ==, "/out/track.wav");
	g_free(path);
}

static void test_empty_filename_uses_title_with_slashes_replaced(void)
{
	gchar *path = build_path("", "Artist / Song", 4, FALSE);

	g_assert_cmpstr(path, ==, "/out/Artist - Song.wav");
	g_free(path);
}

static void test_absent_filename_uses_title(void)
{
	gchar *path = build_path(NULL, "Some Title", 2, TRUE);

	g_assert_cmpstr(path, ==, "/out/Some Title.wav");
	g_free(path);
}

static void test_empty_title_falls_back_to_position(void)
{
	gchar *path = build_path(NULL, "", 7, FALSE);

	g_assert_cmpstr(path, ==, "/out/xmms-7.wav");
	g_free(path);
}

static void test_absent_title_falls_back_to_position(void)
{
	gchar *path = build_path(NULL, NULL, 0, TRUE);

	g_assert_cmpstr(path, ==, "/out/xmms-0.wav");
	g_free(path);
}

static void test_extension_only_filename_needs_title(void)
{
	gchar *path = build_path(".mp3", "Fallback Title", 1, FALSE);

	g_assert_cmpstr(path, ==, "/out/Fallback Title.wav");
	g_free(path);
}

static void test_normal_filename_does_not_need_title(void)
{
	g_assert_false(disk_writer_naming_needs_title("track.mp3", TRUE));
	g_assert_false(disk_writer_naming_needs_title("track.mp3", FALSE));
	g_assert_false(disk_writer_naming_needs_title("/music/track", FALSE));
}

static void test_empty_or_absent_filename_needs_title(void)
{
	g_assert_true(disk_writer_naming_needs_title(NULL, TRUE));
	g_assert_true(disk_writer_naming_needs_title(NULL, FALSE));
	g_assert_true(disk_writer_naming_needs_title("", TRUE));
	g_assert_true(disk_writer_naming_needs_title("", FALSE));
	g_assert_true(disk_writer_naming_needs_title(".mp3", FALSE));
}

static void test_indexed_paths(void)
{
	gchar *path = disk_writer_naming_indexed_path("/out/track.wav", 0);

	g_assert_cmpstr(path, ==, "/out/track.wav");
	g_free(path);
	path = disk_writer_naming_indexed_path("/out/track.wav", 1);
	g_assert_cmpstr(path, ==, "/out/track-1.wav");
	g_free(path);
	path = disk_writer_naming_indexed_path("/out/track.wav", 2);
	g_assert_cmpstr(path, ==, "/out/track-2.wav");
	g_free(path);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/disk-writer/naming-suffix",
			test_suffix_keeps_last_extension);
	g_test_add_func("/disk-writer/naming-no-suffix",
			test_no_suffix_strips_last_extension);
	g_test_add_func("/disk-writer/naming-basename",
			test_filename_uses_only_its_basename);
	g_test_add_func("/disk-writer/naming-title-slash",
			test_empty_filename_uses_title_with_slashes_replaced);
	g_test_add_func("/disk-writer/naming-title",
			test_absent_filename_uses_title);
	g_test_add_func("/disk-writer/naming-empty-title",
			test_empty_title_falls_back_to_position);
	g_test_add_func("/disk-writer/naming-absent-title",
			test_absent_title_falls_back_to_position);
	g_test_add_func("/disk-writer/naming-extension-only",
			test_extension_only_filename_needs_title);
	g_test_add_func("/disk-writer/needs-title-normal",
			test_normal_filename_does_not_need_title);
	g_test_add_func("/disk-writer/needs-title-empty",
			test_empty_or_absent_filename_needs_title);
	g_test_add_func("/disk-writer/indexed-paths", test_indexed_paths);
	return g_test_run();
}
