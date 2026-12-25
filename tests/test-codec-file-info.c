#include <glib/gstdio.h>
#include <locale.h>
#include <stdio.h>
#include "input-harness.h"

static char *make_fixture(const char *name, const char *options, gboolean tagged)
{
	static const char tags[] =
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata album=Weather -metadata track=3 "
		"-metadata date=2025-04-12 -metadata genre=Jazz "
		"-metadata comment=Live -metadata 'album_artist=Weather People' "
		"-metadata disc=2/3 -metadata 'composer=Frédéric Chopin'";
	gchar *path = g_build_filename(g_get_home_dir(), name, NULL);
	g_autofree char *quoted = g_shell_quote(path);
	g_autofree char *command = g_strdup_printf(
		"ffmpeg -nostdin -loglevel error -y -f lavfi -i sine=r=48000:d=3 "
		"%s %s %s", options, tagged ? tags : "", quoted);
	GError *error = NULL;
	int status;

	if (g_mkdir_with_parents(g_get_home_dir(), 0700) != 0)
		g_error("Cannot create fixture directory: %s", g_get_home_dir());
	g_spawn_command_line_sync(command, NULL, NULL, &status, &error);
	g_assert_no_error(error);
	g_spawn_check_wait_status(status, &error);
	g_assert_no_error(error);
	return path;
}

static gchar *read_fixture(const char *path, gsize *length)
{
	gchar *data = NULL;

	if (!g_file_get_contents(path, &data, length, NULL))
		g_error("Cannot read fixture %s", path);
	return data;
}

static void assert_untagged(GtkWidget *dialog)
{
	g_assert_cmpstr(input_harness_info_field(dialog, "artist"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "album-artist"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "title"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "album"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "disc"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "track"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "year"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "genre"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "composer"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "comment"), ==, "");
}

static void assert_bitrate_known(GtkWidget *dialog)
{
	const gchar *text = input_harness_info_field(dialog, "bitrate");
	int kbps = 0;
	int matched = sscanf(text, "%d kbps", &kbps);

	g_assert_cmpint(matched, ==, 1);
	g_assert_cmpint(kbps, >, 0);
}

static void test_tagged_m4a(void)
{
	g_autofree char *path = make_fixture("tagged.m4a", "-c:a aac", TRUE);
	g_autofree char *plain = make_fixture("untagged.m4a", "-c:a aac", FALSE);
	gsize before_length, after_length;
	g_autofree gchar *before = read_fixture(path, &before_length);
	InputCapture audio;

	input_harness_open(AAC_MODULE, &audio);

	GtkWidget *dialog = input_harness_file_info(path);

	g_assert_true(input_harness_info_readonly(dialog));
	g_assert_cmpstr(input_harness_info_field(dialog, "filename"), ==, path);
	g_assert_cmpstr(input_harness_info_field(dialog, "artist"), ==, "Trio");
	g_assert_cmpstr(input_harness_info_field(dialog, "album-artist"), ==,
			"Weather People");
	g_assert_cmpstr(input_harness_info_field(dialog, "title"), ==, "Rain");
	g_assert_cmpstr(input_harness_info_field(dialog, "album"), ==, "Weather");
	g_assert_cmpstr(input_harness_info_field(dialog, "disc"), ==, "2");
	g_assert_cmpstr(input_harness_info_field(dialog, "track"), ==, "3");
	g_assert_cmpstr(input_harness_info_field(dialog, "year"), ==,
			"2025-04-12");
	g_assert_cmpstr(input_harness_info_field(dialog, "genre"), ==, "Jazz");
	g_assert_cmpstr(input_harness_info_field(dialog, "composer"), ==,
			"Frédéric Chopin");
	g_assert_cmpstr(input_harness_info_field(dialog, "comment"), ==, "Live");
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==,
			"0:03");
	assert_bitrate_known(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==,
			"48000 Hz");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==,
			"Mono");
	input_harness_close_file_info(dialog);

	dialog = input_harness_file_info(plain);
	g_assert_true(input_harness_info_readonly(dialog));
	assert_untagged(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==,
			"0:03");
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==,
			"48000 Hz");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==,
			"Mono");
	input_harness_close_file_info(dialog);

	g_autofree gchar *after = read_fixture(path, &after_length);
	g_assert_cmpuint(after_length, ==, before_length);
	g_assert_cmpmem(after, after_length, before, before_length);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
	g_assert_cmpint(g_remove(plain), ==, 0);
}

static void test_alac(void)
{
	g_autofree char *path = make_fixture("lossless.m4a", "-c:a alac -ac 2",
					     TRUE);
	InputCapture audio;

	input_harness_open(AAC_MODULE, &audio);
	GtkWidget *dialog = input_harness_file_info(path);

	g_assert_true(input_harness_info_readonly(dialog));
	g_assert_cmpstr(input_harness_info_field(dialog, "artist"), ==, "Trio");
	g_assert_cmpstr(input_harness_info_field(dialog, "album"), ==,
			"Weather");
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==,
			"0:03");
	assert_bitrate_known(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==,
			"48000 Hz");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==,
			"Stereo");
	input_harness_close_file_info(dialog);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_adts(void)
{
	g_autofree char *path = make_fixture("raw.aac", "-c:a aac -f adts",
					     FALSE);
	InputCapture audio;

	input_harness_open(AAC_MODULE, &audio);
	GtkWidget *dialog = input_harness_file_info(path);

	g_assert_true(input_harness_info_readonly(dialog));
	g_assert_cmpstr(input_harness_info_field(dialog, "filename"), ==, path);
	assert_untagged(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "N/A");
	g_assert_cmpstr(input_harness_info_field(dialog, "bitrate"), ==, "N/A");
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==,
			"48000 Hz");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==,
			"Mono");
	input_harness_close_file_info(dialog);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

int main(int argc, char **argv)
{
	setlocale(LC_ALL, "C");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	gtk_init();
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/codec-file-info/m4a", test_tagged_m4a);
	g_test_add_func("/codec-file-info/alac", test_alac);
	g_test_add_func("/codec-file-info/adts", test_adts);
	return g_test_run();
}
