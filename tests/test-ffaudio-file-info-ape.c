#include <locale.h>
#include <stdio.h>
#include "audio-fixture.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"

static gchar *write_file_info_ape(AudioFixtureContext *ctx, const char *name,
				  guint channels, gboolean tagged)
{
	GByteArray *bytes = ffaudio_fixture_build_ape(3 * 48000, channels, 3800,
						      16);

	g_assert_nonnull(bytes);
	if (tagged)
		ffaudio_fixture_append_ape_tag(bytes);
	g_autofree gchar *path = g_build_filename(audio_fixture_case_dir(ctx),
						  name, NULL);

	gboolean written = g_file_set_contents(path, (const gchar *) bytes->data,
					      bytes->len, NULL);

	g_assert_true(written);
	g_byte_array_unref(bytes);
	return g_strdup(path);
}

static void assert_ape_tagged(GtkWidget *dialog)
{
	g_assert_cmpstr(input_harness_info_field(dialog, "artist"), ==, "Trio");
	g_assert_cmpstr(input_harness_info_field(dialog, "album-artist"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "title"), ==, "Rain");
	g_assert_cmpstr(input_harness_info_field(dialog, "album"), ==, "Weather");
	g_assert_cmpstr(input_harness_info_field(dialog, "disc"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "track"), ==, "3");
	g_assert_cmpstr(input_harness_info_field(dialog, "year"), ==, "2025");
	g_assert_cmpstr(input_harness_info_field(dialog, "genre"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "composer"), ==, "");
	g_assert_cmpstr(input_harness_info_field(dialog, "comment"), ==, "");
}

static void assert_ape_untagged(GtkWidget *dialog)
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

static void assert_ape_bitrate(GtkWidget *dialog)
{
	const gchar *text = input_harness_info_field(dialog, "bitrate");
	int kbps = 0;

	int matched = sscanf(text, "%d kbps", &kbps);

	g_assert_cmpint(matched, ==, 1);
	g_assert_cmpint(kbps, >, 0);
}

static void test_ape(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-file-info-ape");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "ape");
	g_autofree gchar *tagged = write_file_info_ape(ctx, "tagged.ape", 1,
						       TRUE);
	g_autofree gchar *stereo = write_file_info_ape(ctx, "stereo.ape", 2,
						       TRUE);
	g_autofree gchar *plain = write_file_info_ape(ctx, "plain.ape", 1,
						      FALSE);
	gsize before_length = 0, after_length = 0;
	g_autofree gchar *before = NULL;
	gboolean read = g_file_get_contents(tagged, &before, &before_length,
					    &error);

	g_assert_true(read);
	g_assert_no_error(error);
	InputCapture audio;

	input_harness_open(FFAUDIO_MODULE, &audio);
	GtkWidget *dialog = input_harness_file_info(tagged);

	g_assert_true(input_harness_info_readonly(dialog));
	g_assert_cmpstr(input_harness_info_field(dialog, "filename"), ==,
			tagged);
	assert_ape_tagged(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:03");
	assert_ape_bitrate(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==, "48000 Hz");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==, "Mono");
	input_harness_close_file_info(dialog);

	dialog = input_harness_file_info(stereo);
	g_assert_true(input_harness_info_readonly(dialog));
	assert_ape_tagged(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==,
			"Stereo");
	input_harness_close_file_info(dialog);

	dialog = input_harness_file_info(plain);
	g_assert_true(input_harness_info_readonly(dialog));
	assert_ape_untagged(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:03");
	assert_ape_bitrate(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "rate"), ==, "48000 Hz");
	g_assert_cmpstr(input_harness_info_field(dialog, "channels"), ==, "Mono");
	input_harness_close_file_info(dialog);

	g_autofree gchar *after = NULL;

	read = g_file_get_contents(tagged, &after, &after_length, &error);
	g_assert_true(read);
	g_assert_no_error(error);
	g_assert_cmpuint(after_length, ==, before_length);
	g_assert_cmpmem(after, after_length, before, before_length);
	input_harness_close();
}

void ffaudio_register_ape_file_info_test(void)
{
	g_test_add_func("/ffaudio-file-info/ape", test_ape);
}
