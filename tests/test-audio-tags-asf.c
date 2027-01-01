#include <glib/gstdio.h>
#include <string.h>
#include "Input/audio-tags.h"

static gchar *make_wma_fixture(const gchar *dir, const gchar *name,
			       const gchar *key, const gchar *value)
{
	gchar *path = g_build_filename(dir, name, NULL);
	g_autofree gchar *quoted = g_shell_quote(path);
	g_autofree gchar *key_quoted = g_shell_quote(key);
	g_autofree gchar *value_quoted = g_shell_quote(value);
	g_autofree gchar *command = g_strdup_printf(
		"ffmpeg -nostdin -loglevel error -y -f lavfi "
		"-i sine=r=48000:d=0.2 -c:a wmav2 -f asf "
		"-metadata %s=%s %s", key_quoted, value_quoted, quoted);
	int status = 0;
	GError *error = NULL;

	g_spawn_command_line_sync(command, NULL, NULL, &status, &error);
	g_assert_no_error(error);
	g_spawn_check_wait_status(status, &error);
	g_assert_no_error(error);
	g_test_message("audio-fixture: recipe=\"ffmpeg wmav2 ASF native key %s\"; "
		       "tool=ffmpeg; mutation=none; rerun=\"%s\"",
		       key, command);
	return path;
}

static void test_asf_native_keys(void)
{
	gchar *dir = g_dir_make_tmp("xmms-tags-asf-XXXXXX", NULL);
	static const struct {
		const char *key;
		const char *value;
		int field;
	} cases[] = {
		{ "title", "Native Title", 0 },
		{ "artist", "Solo Artist", 1 },
		{ "author", "Author Name", 1 },
		{ "album", "Native Album", 2 },
		{ "WM/AlbumTitle", "WM Album", 2 },
		{ "track", "7", 3 },
		{ "WM/PartOfSet", "2/4", 4 },
		{ "genre", "Jazz", 5 },
		{ "WM/Year", "2025", 6 },
		{ "comment", "Live comment", 7 },
		{ "composer", "Frédéric Chopin", 8 },
	};
	AudioTags tags;

	for (gsize i = 0; i < G_N_ELEMENTS(cases); i++)
	{
		g_autofree gchar *name = g_strdup_printf("key-%zu.wma", i);
		g_autofree gchar *path = make_wma_fixture(
			dir, name, cases[i].key, cases[i].value);

		g_assert_true(audio_tags_read_local(path, &tags));
		switch (cases[i].field)
		{
		case 0:
			g_assert_cmpstr(tags.title, ==, cases[i].value);
			break;
		case 1:
			g_assert_cmpstr(tags.artist, ==, cases[i].value);
			break;
		case 2:
			g_assert_cmpstr(tags.album, ==, cases[i].value);
			break;
		case 3:
			g_assert_cmpint(tags.track, ==, 7);
			break;
		case 4:
			g_assert_cmpint(tags.disc, ==, 2);
			break;
		case 5:
			g_assert_cmpstr(tags.genre, ==, cases[i].value);
			break;
		case 6:
			g_assert_cmpstr(tags.date, ==, cases[i].value);
			g_assert_cmpint(tags.year, ==, 2025);
			break;
		case 7:
			g_assert_cmpstr(tags.comment, ==, cases[i].value);
			break;
		case 8:
			g_assert_cmpstr(tags.composer, ==, cases[i].value);
			break;
		}
		audio_tags_clear(&tags);
	}
	GDir *entries = g_dir_open(dir, 0, NULL);
	const gchar *entry;

	while ((entry = g_dir_read_name(entries)))
	{
		g_autofree gchar *path = g_build_filename(dir, entry, NULL);

		g_remove(path);
	}
	g_dir_close(entries);
	g_rmdir(dir);
	g_free(dir);
}

void audio_tags_register_asf_tests(void)
{
	g_test_add_func("/audio-tags/asf-native-keys", test_asf_native_keys);
}
