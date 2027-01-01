#include <locale.h>
#include <string.h>

#include <glib.h>
#include <gtk/gtk.h>

#include "audio-fixture.h"
#include "file-info-dialog-test.h"
#include "input-harness.h"
#include "libxmms/work.h"

#ifndef FFAUDIO_MODULE
#define FFAUDIO_MODULE "libffaudio.so"
#endif

static void test_file_info_box_is_async(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("vorbis-fileinfo-async");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 12000, 1,
						       440.0);
	GError *error = NULL;
	InputCapture audio;
	InputPlugin *plugin;
	GtkWidget *dialog;
	gchar *path;

	audio_fixture_begin_case(ctx, "tagged");
	path = audio_fixture_encode_custom(
		ctx, &spec, "tagged.ogg", "libvorbis",
		"-c:a libvorbis -f ogg",
		"-metadata title=AsyncTitle -metadata artist=AsyncArtist "
		"-metadata album=AsyncAlbum -metadata tracknumber=7 "
		"-metadata comment=AsyncComment", &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	g_assert_nonnull(plugin->file_info_box);

	plugin->file_info_box(path);
	dialog = file_info_test_find_window("vorbis-file-info");
	g_assert_nonnull(dialog);
	gpointer busy = g_object_get_data(G_OBJECT(dialog), "file-info-busy");

	g_assert_nonnull(busy);
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-title"),
			!=, "AsyncTitle");
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-artist"),
			==, "");
	g_assert_true(file_info_test_wait_idle(dialog));
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-title"),
			==, "AsyncTitle");
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-artist"),
			==, "AsyncArtist");
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-album"),
			==, "AsyncAlbum");
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-track"),
			==, "7");
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-comment"),
			==, "AsyncComment");
	gtk_window_destroy(GTK_WINDOW(dialog));
	g_assert_null(file_info_test_find_window("vorbis-file-info"));

	plugin->file_info_box(path);
	dialog = file_info_test_find_window("vorbis-file-info");
	g_assert_nonnull(dialog);
	busy = g_object_get_data(G_OBJECT(dialog), "file-info-busy");
	g_assert_nonnull(busy);
	gtk_window_destroy(GTK_WINDOW(dialog));
	g_assert_null(file_info_test_find_window("vorbis-file-info"));
	while (g_main_context_iteration(NULL, FALSE))
		;
	xmms_work_shutdown_all();
	g_assert_null(file_info_test_find_window("vorbis-file-info"));

	plugin->file_info_box(path);
	dialog = file_info_test_find_window("vorbis-file-info");
	g_assert_nonnull(dialog);
	g_assert_true(file_info_test_wait_idle(dialog));
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-artist"),
			==, "AsyncArtist");
	GtkWidget *title_entry = file_info_test_find_named(dialog,
							   "vorbis-title");
	GtkWidget *save_button = file_info_test_find_named(dialog,
							  "vorbis-save");

	g_assert_true(GTK_IS_EDITABLE(title_entry));
	g_assert_true(GTK_IS_BUTTON(save_button));
	gtk_editable_set_text(GTK_EDITABLE(title_entry), "EditedTitle 雨");
	g_signal_emit_by_name(save_button, "clicked");
	g_assert_null(file_info_test_find_window("vorbis-file-info"));

	plugin->file_info_box(path);
	dialog = file_info_test_find_window("vorbis-file-info");
	g_assert_nonnull(dialog);
	g_assert_true(file_info_test_wait_idle(dialog));
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-title"),
			==, "EditedTitle 雨");
	g_assert_cmpstr(file_info_test_entry_text(dialog, "vorbis-artist"),
			==, "AsyncArtist");
	gtk_window_destroy(GTK_WINDOW(dialog));
	g_assert_null(file_info_test_find_window("vorbis-file-info"));
	input_harness_close();
	g_free(path);
}

int main(int argc, char **argv)
{
	setlocale(LC_ALL, "");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	gtk_init();
	g_test_add_func("/vorbis-fileinfo/async-dialog",
			test_file_info_box_is_async);
	return g_test_run();
}
