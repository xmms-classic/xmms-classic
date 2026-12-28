#include <locale.h>
#include <string.h>

#include <glib.h>
#include <gtk/gtk.h>

#include "audio-fixture.h"
#include "input-harness.h"
#include "libxmms/work.h"

#ifndef VORBIS_MODULE
#define VORBIS_MODULE "libvorbis.so"
#endif

void widget_connect_key(GtkWidget *widget, gpointer cb, gpointer data)
{
	(void) widget;
	(void) cb;
	(void) data;
}

gboolean util_dialog_keypress_cb(GtkWidget *widget, gpointer event,
				 gpointer data)
{
	(void) widget;
	(void) event;
	(void) data;
	return FALSE;
}

static GtkWidget *find_named(GtkWidget *root, const char *name)
{
	GtkWidget *child;

	if (g_strcmp0(gtk_widget_get_name(root), name) == 0)
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		GtkWidget *found = find_named(child, name);

		if (found)
			return found;
	}
	return NULL;
}

static GtkWidget *find_info_window(void)
{
	GList *windows = gtk_window_list_toplevels();
	GtkWidget *dialog = NULL;

	for (GList *node = windows; node; node = node->next)
		if (g_strcmp0(gtk_widget_get_name(GTK_WIDGET(node->data)),
			      "vorbis-file-info") == 0)
		{
			dialog = GTK_WIDGET(node->data);
			break;
		}
	g_list_free(windows);
	return dialog;
}

static const gchar *entry_text(GtkWidget *dialog, const char *name)
{
	GtkWidget *entry = find_named(dialog, name);

	g_assert_nonnull(entry);
	g_assert_true(GTK_IS_EDITABLE(entry));
	return gtk_editable_get_text(GTK_EDITABLE(entry));
}

static gboolean wait_file_info_idle(GtkWidget *dialog)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (dialog && g_object_get_data(G_OBJECT(dialog),
					   "file-info-busy") &&
	       g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(1000);
	}
	return dialog &&
		!g_object_get_data(G_OBJECT(dialog), "file-info-busy");
}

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
	plugin = input_harness_open(VORBIS_MODULE, &audio);
	g_assert_nonnull(plugin->file_info_box);

	plugin->file_info_box(path);
	dialog = find_info_window();
	g_assert_nonnull(dialog);
	gpointer busy = g_object_get_data(G_OBJECT(dialog), "file-info-busy");

	g_assert_nonnull(busy);
	g_assert_cmpstr(entry_text(dialog, "vorbis-title"), !=,
			"AsyncTitle");
	g_assert_cmpstr(entry_text(dialog, "vorbis-artist"), ==, "");
	g_assert_true(wait_file_info_idle(dialog));
	g_assert_cmpstr(entry_text(dialog, "vorbis-title"), ==,
			"AsyncTitle");
	g_assert_cmpstr(entry_text(dialog, "vorbis-artist"), ==,
			"AsyncArtist");
	g_assert_cmpstr(entry_text(dialog, "vorbis-album"), ==,
			"AsyncAlbum");
	g_assert_cmpstr(entry_text(dialog, "vorbis-track"), ==, "7");
	g_assert_cmpstr(entry_text(dialog, "vorbis-comment"), ==,
			"AsyncComment");
	gtk_window_destroy(GTK_WINDOW(dialog));
	g_assert_null(find_info_window());

	plugin->file_info_box(path);
	dialog = find_info_window();
	g_assert_nonnull(dialog);
	busy = g_object_get_data(G_OBJECT(dialog), "file-info-busy");
	g_assert_nonnull(busy);
	gtk_window_destroy(GTK_WINDOW(dialog));
	g_assert_null(find_info_window());
	while (g_main_context_iteration(NULL, FALSE))
		;
	xmms_work_shutdown_all();
	g_assert_null(find_info_window());

	plugin->file_info_box(path);
	dialog = find_info_window();
	g_assert_nonnull(dialog);
	g_assert_true(wait_file_info_idle(dialog));
	g_assert_cmpstr(entry_text(dialog, "vorbis-artist"), ==,
			"AsyncArtist");
	gtk_window_destroy(GTK_WINDOW(dialog));
	g_assert_null(find_info_window());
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
