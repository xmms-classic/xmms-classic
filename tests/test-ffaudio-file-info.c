#include <locale.h>
#include <stdio.h>
#include "audio-fixture.h"
#include "input-harness.h"

static gchar *make_flac(AudioFixtureContext *ctx, const char *name,
			guint channels, gboolean tagged, GError **error)
{
	static const char tags[] =
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata album=Weather -metadata track=3 "
		"-metadata date=2025-04-12 -metadata genre=Jazz "
		"-metadata comment=Live";
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 3 * 48000,
						       channels, 440.0);
	gchar *path = audio_fixture_encode_custom(
		ctx, &spec, name, "flac", "-c:a flac -f flac",
		tagged ? tags : NULL, error);

	if (path && !audio_fixture_verify_clean(ctx, &spec, path, TRUE, error))
	{
		g_free(path);
		return NULL;
	}
	return path;
}

static void assert_untagged(GtkWidget *dialog)
{
	g_assert_cmpstr(input_harness_info_field(dialog, "artist"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "title"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "album"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "track"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "year"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "genre"), ==, "");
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

static void test_flac(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-file-info");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "tagged");
	g_autofree gchar *path = make_flac(ctx, "tagged.flac", 2, TRUE, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autofree gchar *plain = make_flac(ctx, "plain.flac", 1, FALSE, &error);
	g_assert_no_error(error);
	g_assert_nonnull(plain);
	gsize before_length = 0, after_length = 0;
	g_autofree gchar *before = NULL;
	gboolean read = g_file_get_contents(path, &before, &before_length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	InputCapture audio;

	input_harness_open(FFAUDIO_MODULE, &audio);
	GtkWidget *dialog = input_harness_file_info(path);

	g_assert_true(input_harness_info_readonly(dialog));
	g_assert_cmpstr(input_harness_info_field(dialog, "filename"), ==, path);
	g_assert_cmpstr(input_harness_info_field(dialog, "artist"), ==, "Trio");
	g_assert_cmpstr(input_harness_info_field(dialog, "title"), ==, "Rain");
	g_assert_cmpstr(input_harness_info_field(dialog, "album"), ==, "Weather");
	g_assert_cmpstr(input_harness_info_field(dialog, "track"), ==, "3");
	g_assert_cmpstr(input_harness_info_field(dialog, "year"), ==,
			"2025-04-12");
	g_assert_cmpstr(input_harness_info_field(dialog, "genre"), ==, "Jazz");
	g_assert_cmpstr(input_harness_info_field(dialog, "comment"), ==, "Live");
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:03");
	assert_bitrate_known(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==, "48000 Hz");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==, "Stereo");
	input_harness_close_file_info(dialog);

	dialog = input_harness_file_info(plain);
	g_assert_true(input_harness_info_readonly(dialog));
	assert_untagged(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:03");
	assert_bitrate_known(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==, "48000 Hz");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==, "Mono");
	input_harness_close_file_info(dialog);

	g_autofree gchar *after = NULL;

	read = g_file_get_contents(path, &after, &after_length, &error);
	g_assert_true(read);
	g_assert_no_error(error);
	g_assert_cmpuint(after_length, ==, before_length);
	g_assert_cmpmem(after, after_length, before, before_length);
	input_harness_close();
}

int main(int argc, char **argv)
{
	setlocale(LC_ALL, "C");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	gtk_init();
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/ffaudio-file-info/flac", test_flac);
	return g_test_run();
}
