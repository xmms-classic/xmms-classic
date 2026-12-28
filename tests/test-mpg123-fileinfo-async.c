#include <locale.h>
#include <stdio.h>
#include <string.h>

#include <glib.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>

#include "file-info-dialog-test.h"
#include "input-harness.h"
#include "Input/mpg123/mpg123.h"
#include "libxmms/work.h"

#ifndef MPG123_MODULE
#define MPG123_MODULE "libmpg123.so"
#endif

static void write_async_mp3(FILE *file)
{
	guint8 frame[417];
	struct id3v1tag_t tag;

	memset(frame, 0, sizeof (frame));
	frame[0] = 0xFF;
	frame[1] = 0xFB;
	frame[2] = 0x90;
	frame[3] = 0x00;
	fwrite(frame, 1, sizeof (frame), file);
	fwrite(frame, 1, sizeof (frame), file);
	memset(&tag, 0, sizeof (tag));
	memcpy(tag.tag, "TAG", 3);
	memcpy(tag.title, "Async Title", strlen("Async Title"));
	memcpy(tag.artist, "Async Artist", strlen("Async Artist"));
	memcpy(tag.album, "Async Album", strlen("Async Album"));
	memcpy(tag.year, "2026", 4);
	memcpy(tag.u.v1_1.comment, "Async Comment",
	       strlen("Async Comment"));
	tag.u.v1_1.__zero = 0;
	tag.u.v1_1.track_number = 4;
	tag.genre = 17;
	fwrite(&tag, 1, sizeof (tag), file);
}

static void test_file_info_box_is_async(void)
{
	gchar *path = NULL;
	GError *error = NULL;
	int fd = g_file_open_tmp("xmms-mpg123-info-XXXXXX", &path, &error);
	FILE *file;
	InputCapture audio;
	InputPlugin *plugin;
	GtkWidget *dialog;

	g_assert_no_error(error);
	g_assert_cmpint(fd, >=, 0);
	file = fdopen(fd, "wb");
	g_assert_nonnull(file);
	write_async_mp3(file);
	int closed = fclose(file);

	g_assert_cmpint(closed, ==, 0);
	plugin = input_harness_open(MPG123_MODULE, &audio);
	g_assert_nonnull(plugin->file_info_box);

	plugin->file_info_box(path);
	dialog = file_info_test_find_window("mpg123-file-info");
	g_assert_nonnull(dialog);
	gpointer busy = g_object_get_data(G_OBJECT(dialog), "file-info-busy");

	g_assert_nonnull(busy);
	g_assert_cmpstr(file_info_test_entry_text(dialog, "mpg123-title"),
			!=, "Async Title");
	g_assert_cmpstr(file_info_test_entry_text(dialog, "mpg123-artist"),
			==, "");
	g_assert_true(file_info_test_wait_idle(dialog));
	g_assert_cmpstr(file_info_test_entry_text(dialog, "mpg123-title"),
			==, "Async Title");
	g_assert_cmpstr(file_info_test_entry_text(dialog, "mpg123-artist"),
			==, "Async Artist");
	g_assert_cmpstr(file_info_test_entry_text(dialog, "mpg123-album"),
			==, "Async Album");
	g_assert_cmpstr(file_info_test_entry_text(dialog, "mpg123-track"),
			==, "4");
	g_assert_cmpstr(file_info_test_entry_text(dialog, "mpg123-comment"),
			==, "Async Comment");
	gtk_window_destroy(GTK_WINDOW(dialog));
	g_assert_null(file_info_test_find_window("mpg123-file-info"));

	plugin->file_info_box(path);
	dialog = file_info_test_find_window("mpg123-file-info");
	g_assert_nonnull(dialog);
	busy = g_object_get_data(G_OBJECT(dialog), "file-info-busy");
	g_assert_nonnull(busy);
	gtk_window_destroy(GTK_WINDOW(dialog));
	g_assert_null(file_info_test_find_window("mpg123-file-info"));
	while (g_main_context_iteration(NULL, FALSE))
		;
	xmms_work_shutdown_all();
	g_assert_null(file_info_test_find_window("mpg123-file-info"));

	plugin->file_info_box(path);
	dialog = file_info_test_find_window("mpg123-file-info");
	g_assert_nonnull(dialog);
	g_assert_true(file_info_test_wait_idle(dialog));
	g_assert_cmpstr(file_info_test_entry_text(dialog, "mpg123-artist"),
			==, "Async Artist");
	gtk_window_destroy(GTK_WINDOW(dialog));
	g_assert_null(file_info_test_find_window("mpg123-file-info"));
	input_harness_close();
	g_remove(path);
	g_free(path);
}

int main(int argc, char **argv)
{
	setlocale(LC_ALL, "");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	gtk_init();
	g_test_add_func("/mpg123-fileinfo/async-dialog",
			test_file_info_box_is_async);
	return g_test_run();
}
