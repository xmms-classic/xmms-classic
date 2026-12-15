#include <glib.h>
#include <glib/gstdio.h>
#include <gtk/gtk.h>
#include <locale.h>
#include <string.h>

#include "../xmms/xmms.h"

Config cfg;
static GList *added_files;
static gint cleared_calls;
static gint played_calls;
static gint list_update_calls;

void playlist_ins(gchar *filename, glong pos)
{
	(void) pos;
	added_files = g_list_append(added_files, g_strdup(filename));
}

void playlistwin_update_list(void)
{
	list_update_calls++;
}

void playlist_clear(void)
{
	cleared_calls++;
}

void playlist_play(void)
{
	played_calls++;
}

static void reset_playlist_state(void)
{
	g_list_free_full(added_files, g_free);
	added_files = NULL;
	cleared_calls = 0;
	played_calls = 0;
	list_update_calls = 0;
}

static void process_events(void)
{
	while (g_main_context_iteration(NULL, FALSE))
		;
}

static GtkWidget *find_button(GtkWidget *widget, const gchar *label)
{
	GtkWidget *child, *found;

	for (child = gtk_widget_get_first_child(widget);
	     child; child = gtk_widget_get_next_sibling(child))
	{
		if (GTK_IS_BUTTON(child))
		{
			const gchar *text = gtk_button_get_label(GTK_BUTTON(child));

			if (text && !g_strcmp0(text, label))
				return child;
		}
		found = find_button(child, label);
		if (found)
			return found;
	}
	return NULL;
}

static GtkWidget *find_entry(GtkWidget *widget)
{
	GtkWidget *child, *found;

	if (GTK_IS_ENTRY(widget))
		return widget;
	for (child = gtk_widget_get_first_child(widget);
	     child; child = gtk_widget_get_next_sibling(child))
	{
		found = find_entry(child);
		if (found)
			return found;
	}
	return NULL;
}

static GListStore *file_list_for_paths(const gchar *first, const gchar *second)
{
	GListStore *store = g_list_store_new(G_TYPE_FILE);
	GFile *file;

	file = g_file_new_for_path(first);
	g_list_store_append(store, file);
	g_object_unref(file);
	if (second)
	{
		file = g_file_new_for_path(second);
		g_list_store_append(store, file);
		g_object_unref(file);
	}
	return store;
}

static void test_add_selected_file(void)
{
	gchar directory[] = "/tmp/xmms-filebrowser-XXXXXX";
	gchar *first_file, *second_file;
	GListStore *store;
	gchar *expected_directory;

	g_assert_nonnull(g_mkdtemp(directory));
	first_file = g_build_filename(directory, "Electronic Fridays.mp3", NULL);
	second_file = g_build_filename(directory, "second.ogg", NULL);
	{
		gboolean first_ok = g_file_set_contents(first_file, "", 0, NULL);
		gboolean second_ok = g_file_set_contents(second_file, "", 0, NULL);

		g_assert_true(first_ok);
		g_assert_true(second_ok);
	}

	reset_playlist_state();
	store = file_list_for_paths(first_file, second_file);
	util_filebrowser_add_selection(G_LIST_MODEL(store), FALSE);
	process_events();

	g_assert_cmpint(cleared_calls, ==, 0);
	g_assert_cmpint(played_calls, ==, 0);
	g_assert_cmpint(list_update_calls, ==, 1);
	g_assert_cmpuint(g_list_length(added_files), ==, 2);
	g_assert_cmpstr(added_files->data, ==, first_file);
	g_assert_cmpstr(added_files->next->data, ==, second_file);

	expected_directory = g_strconcat(directory, "/", NULL);
	g_assert_cmpstr(cfg.filesel_path, ==, expected_directory);
	g_free(expected_directory);
	g_object_unref(store);
	g_free(cfg.filesel_path);
	cfg.filesel_path = NULL;
	g_remove(first_file);
	g_remove(second_file);
	g_rmdir(directory);
	g_free(first_file);
	g_free(second_file);
}

static void test_play_selection_replaces_playlist(void)
{
	gchar directory[] = "/tmp/xmms-filebrowser-XXXXXX";
	gchar *file;
	GListStore *store;

	g_assert_nonnull(g_mkdtemp(directory));
	file = g_build_filename(directory, "track.mp3", NULL);
	{
		gboolean file_ok = g_file_set_contents(file, "", 0, NULL);

		g_assert_true(file_ok);
	}

	reset_playlist_state();
	store = file_list_for_paths(file, NULL);
	util_filebrowser_add_selection(G_LIST_MODEL(store), TRUE);
	process_events();

	g_assert_cmpint(cleared_calls, ==, 1);
	g_assert_cmpint(played_calls, ==, 1);
	g_assert_cmpint(list_update_calls, ==, 1);
	g_assert_cmpuint(g_list_length(added_files), ==, 1);
	g_assert_cmpstr(added_files->data, ==, file);

	g_object_unref(store);
	g_free(cfg.filesel_path);
	cfg.filesel_path = NULL;
	g_remove(file);
	g_rmdir(directory);
	g_free(file);
}

static void test_directory_helper(void)
{
	g_assert_true(util_filebrowser_is_dir("/"));
	g_assert_true(util_filebrowser_is_dir(NULL));
	g_assert_false(util_filebrowser_is_dir("/definitely/not/here"));
}

static gint url_ok_calls;
static gint url_enqueue_calls;
static gchar *url_last_text;

static void url_ok(GtkWidget *button, GtkWidget *entry)
{
	(void) button;
	url_ok_calls++;
	g_free(url_last_text);
	url_last_text = g_strdup(gtk_editable_get_text(GTK_EDITABLE(entry)));
}

static void url_enqueue(GtkWidget *button, GtkWidget *entry)
{
	(void) button;
	url_enqueue_calls++;
	g_free(url_last_text);
	url_last_text = g_strdup(gtk_editable_get_text(GTK_EDITABLE(entry)));
}

static void url_history_clear(void)
{
	g_list_free_full(cfg.url_history, g_free);
	cfg.url_history = NULL;
	g_free(url_last_text);
	url_last_text = NULL;
	url_ok_calls = 0;
	url_enqueue_calls = 0;
}

static void test_add_url_ok(void)
{
	GtkWidget *window, *entry, *ok;

	window = util_create_add_url_window("Enter URL to add:", url_ok, NULL);
	g_assert_true(GTK_IS_WINDOW(window));

	entry = find_entry(window);
	g_assert_nonnull(entry);
	ok = find_button(window, "OK");
	g_assert_nonnull(ok);
	g_assert_null(find_button(window, "Enqueue"));

	gtk_editable_set_text(GTK_EDITABLE(entry),
			      "http://example.com/stream");
	g_signal_emit_by_name(ok, "clicked");

	g_assert_cmpint(url_ok_calls, ==, 1);
	g_assert_cmpstr(url_last_text, ==, "http://example.com/stream");
	g_assert_cmpuint(g_list_length(cfg.url_history), ==, 1);
	g_assert_cmpstr(cfg.url_history->data, ==, "http://example.com/stream");

	url_history_clear();
	gtk_window_destroy(GTK_WINDOW(window));
}

static void test_add_url_enqueue(void)
{
	GtkWidget *window, *entry, *ok, *enqueue;

	window = util_create_add_url_window("Enter URL to add:", url_ok,
					    url_enqueue);
	entry = find_entry(window);
	g_assert_nonnull(entry);
	ok = find_button(window, "OK");
	g_assert_nonnull(ok);
	enqueue = find_button(window, "Enqueue");
	g_assert_nonnull(enqueue);

	gtk_editable_set_text(GTK_EDITABLE(entry), "http://example.com/next");
	g_signal_emit_by_name(enqueue, "clicked");

	g_assert_cmpint(url_enqueue_calls, ==, 1);
	g_assert_cmpint(url_ok_calls, ==, 0);
	g_assert_cmpstr(url_last_text, ==, "http://example.com/next");

	url_history_clear();
	gtk_window_destroy(GTK_WINDOW(window));
}

int main(int argc, char **argv)
{
	setlocale(LC_ALL, "C");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	gtk_init();
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/filebrowser/add-selected-file",
			test_add_selected_file);
	g_test_add_func("/filebrowser/play-selection",
			test_play_selection_replaces_playlist);
	g_test_add_func("/filebrowser/directory-helper",
			test_directory_helper);
	g_test_add_func("/add-url/ok", test_add_url_ok);
	g_test_add_func("/add-url/enqueue", test_add_url_enqueue);

	return g_test_run();
}
