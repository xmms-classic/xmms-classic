#include <locale.h>
#include <string.h>
#include <glib/gstdio.h>
#include <libxmms/configfile.h>
#include "audio-fixture.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "file-info-dialog-test.h"

static void assert_editable_tag(GtkWidget *dialog, const char *name,
				const char *expected)
{
	g_assert_cmpstr(file_info_test_entry_text(dialog, name), ==, expected);
}

void ffaudio_test_assert_tagged_mp3(GtkWidget *dialog)
{
	assert_editable_tag(dialog, "file-info-artist", "Trio");
	g_assert_cmpstr(input_harness_info_field(dialog, "album-artist"), ==,
			"Weather People");
	assert_editable_tag(dialog, "file-info-title", "Rain");
	assert_editable_tag(dialog, "file-info-album", "Weather");
	g_assert_cmpstr(input_harness_info_field(dialog, "disc"), ==, "2");
	assert_editable_tag(dialog, "file-info-track", "3");
	assert_editable_tag(dialog, "file-info-year", "2025-04-12");
	assert_editable_tag(dialog, "file-info-genre", "Jazz");
	g_assert_cmpstr(input_harness_info_field(dialog, "composer"), ==,
			"Frédéric Chopin");
	assert_editable_tag(dialog, "file-info-comment", "Live");
}

static void set_entry(GtkWidget *dialog, const char *name, const char *text)
{
	GtkWidget *entry = file_info_test_find_named(dialog, name);

	g_assert_nonnull(entry);
	g_assert_true(GTK_IS_EDITABLE(entry));
	gtk_editable_set_text(GTK_EDITABLE(entry), text);
}

static void click_button(GtkWidget *dialog, const char *name)
{
	GtkWidget *button = file_info_test_find_named(dialog, name);

	g_assert_nonnull(button);
	g_assert_true(GTK_IS_BUTTON(button));
	g_signal_emit_by_name(button, "clicked");
}

static void assert_bitrate_known(GtkWidget *dialog)
{
	const gchar *text = input_harness_info_field(dialog, "bitrate");
	int kbps = 0;

	int matched = sscanf(text, "%d kbps", &kbps);

	g_assert_cmpint(matched, ==, 1);
	g_assert_cmpint(kbps, >, 0);
}

static void test_mp3_editor(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-file-info-id3");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 440.0);

	audio_fixture_begin_case(ctx, "editor");
	g_autofree gchar *mp3 = ffaudio_fixture_encode_mp3(
		ctx, &spec, "editable.mp3", ffaudio_fixture_flac_tags, &error);
	g_assert_no_error(error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	GtkWidget *dialog = input_harness_file_info(mp3);

	ffaudio_test_assert_tagged_mp3(dialog);
	g_assert_cmpstr(input_harness_info_field(dialog, "duration"), ==, "0:01");
	assert_bitrate_known(dialog);
	set_entry(dialog, "file-info-title", "Edited Rain");
	set_entry(dialog, "file-info-artist", "Edited Trio");
	set_entry(dialog, "file-info-album", "Edited Weather");
	set_entry(dialog, "file-info-track", "7");
	set_entry(dialog, "file-info-year", "2026");
	set_entry(dialog, "file-info-genre", "Rock");
	set_entry(dialog, "file-info-comment", "Edited Live");
	click_button(dialog, "file-info-save");
	g_assert_null(file_info_test_find_window("file-info"));

	plugin->file_info_box(mp3);
	dialog = file_info_test_find_window("file-info");
	g_assert_nonnull(dialog);
	g_assert_true(file_info_test_wait_idle(dialog));
	assert_editable_tag(dialog, "file-info-title", "Edited Rain");
	assert_editable_tag(dialog, "file-info-artist", "Edited Trio");
	assert_editable_tag(dialog, "file-info-album", "Edited Weather");
	assert_editable_tag(dialog, "file-info-track", "7");
	assert_editable_tag(dialog, "file-info-year", "2026");
	assert_editable_tag(dialog, "file-info-genre", "Rock");
	assert_editable_tag(dialog, "file-info-comment", "Edited Live");
	input_harness_close_file_info(dialog);
	input_harness_close();
}

static void test_mp3_editor_disable_id3v2(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-file-info-id3-v1");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 440.0);

	audio_fixture_begin_case(ctx, "disable-id3v2");
	g_autofree gchar *mp3 = ffaudio_fixture_encode_mp3(
		ctx, &spec, "id3v1.mp3", ffaudio_fixture_flac_tags, &error);
	g_assert_no_error(error);
	g_autofree gchar *path = g_build_filename(
		ffaudio_vorbis_config_dir(), "config", NULL);
	ConfigFile *cfg = xmms_cfg_new();

	xmms_cfg_write_boolean(cfg, "ffaudio", "disable_id3v2", TRUE);
	g_assert_true(xmms_cfg_write_file(cfg, path));
	xmms_cfg_free(cfg);
	g_autofree gchar *original = NULL;
	gsize original_len = 0;

	gboolean read_original = g_file_get_contents(mp3, &original,
						      &original_len, NULL);

	g_assert_true(read_original);
	gsize audio_end = original_len;

	if (original_len >= 128 &&
	    memcmp(original + original_len - 128, "TAG", 3) == 0)
		audio_end -= 128;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	GtkWidget *dialog = input_harness_file_info(mp3);

	g_assert_nonnull(dialog);
	set_entry(dialog, "file-info-title", "Only V1");
	set_entry(dialog, "file-info-artist", "Legacy");
	set_entry(dialog, "file-info-year", "2026");
	click_button(dialog, "file-info-save");
	g_assert_null(file_info_test_find_window("file-info"));
	g_autofree gchar *saved = NULL;
	gsize saved_len = 0;

	gboolean read_saved = g_file_get_contents(mp3, &saved, &saved_len,
						   NULL);

	g_assert_true(read_saved);
	g_assert_cmpuint(saved_len, ==, audio_end + 128);
	g_assert_cmpmem(saved, audio_end, original, audio_end);
	g_assert_cmpmem(saved + audio_end, 3, "TAG", 3);
	g_autofree gchar *v1_title = g_strndup(saved + audio_end + 3, 30);

	g_assert_cmpstr(v1_title, ==, "Only V1");
	g_autofree gchar *v1_artist = g_strndup(saved + audio_end + 33, 30);

	g_assert_cmpstr(v1_artist, ==, "Legacy");
	g_unlink(path);
	input_harness_close();
}

void ffaudio_register_mp3_file_info_test(void)
{
	g_test_add_func("/ffaudio-file-info/mp3-editor", test_mp3_editor);
	g_test_add_func("/ffaudio-file-info/mp3-editor-disable-id3v2",
			test_mp3_editor_disable_id3v2);
}
