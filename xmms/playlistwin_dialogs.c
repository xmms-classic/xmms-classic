/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2006  Haavard Kvaalen
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "playlistwin_internal.h"
#include "libxmms/dirbrowser.h"
#include "libxmms/util.h"

#include <errno.h>

static GtkWidget *playlistwin_url_window = NULL;
static GtkWidget *playlistwin_save_filesel = NULL;
static GtkFileDialog *playlistwin_load_filesel = NULL;

static const gchar *const playlist_open_patterns[] = {
	"*.m3u", "*.M3U", "*.pls", "*.PLS", NULL
};

static const gchar *const m3u_patterns[] = { "*.m3u", "*.M3U", NULL };
static const gchar *const pls_patterns[] = { "*.pls", "*.PLS", NULL };
static const gchar *const all_patterns[] = { "*", NULL };

static void playlistwin_widget_destroyed(GtkWidget *widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

void playlistwin_show_filebrowser(void)
{
	util_show_filebrowser(GTK_WINDOW(playlistwin), FALSE);
}

static void playlistwin_url_ok_clicked(GtkWidget * w, GtkWidget * entry)
{
	const char *text;
	char *temp, *stripped;

	text = gtk_editable_get_text(GTK_EDITABLE(entry));
	if (text && *text)
	{
		stripped = g_strdup(text);
		g_strstrip(stripped);
		if(strstr(stripped, ":/") == NULL && stripped[0] != '/')
			temp = g_strconcat("http://", stripped, NULL);
		else
			temp = g_strdup(stripped);
		playlist_add_url_string(temp);
		g_free(temp);
		g_free(stripped);
	}
	gtk_window_destroy(GTK_WINDOW(playlistwin_url_window));
}

void playlistwin_show_add_url_window(void)
{
	if(!playlistwin_url_window)
	{
		playlistwin_url_window = util_create_add_url_window(_("Enter URL to add:"), playlistwin_url_ok_clicked, NULL);
		gtk_window_set_transient_for(GTK_WINDOW(playlistwin_url_window), GTK_WINDOW(playlistwin));
		g_signal_connect(playlistwin_url_window, "destroy",
				 G_CALLBACK(playlistwin_widget_destroyed),
				 &playlistwin_url_window);
		gtk_window_present(GTK_WINDOW(playlistwin_url_window));
	}

}

static void playlistwin_add_dir_handler(const gchar *dir)
{
	g_free(cfg.filesel_path);
	cfg.filesel_path = g_strdup(dir);
	playlist_add_dir(dir);
}

void playlistwin_show_dirbrowser(void)
{
	xmms_show_dir_browser(GTK_WINDOW(playlistwin), _("Add directory"),
			      cfg.filesel_path, TRUE,
			      playlistwin_add_dir_handler);
}

void playlistwin_fileinfo(void)
{
	GList *list = playlist_get_selected();
	if (list != NULL)
	{
		playlist_fileinfo(GPOINTER_TO_INT(list->data));
		g_list_free(list);
	}
	else
		playlist_fileinfo_current();
}

static void playlistwin_save_playlist_error(const gchar *path, gint saved_errno)
{
	GtkAlertDialog *dialog;
	gchar *text;

	text = g_strdup_printf(_("Error writing playlist \"%s\": %s"),
			       path, g_strerror(saved_errno));
	dialog = gtk_alert_dialog_new("%s", _("Unable to write playlist!"));
	gtk_alert_dialog_set_detail(dialog, text);
	gtk_alert_dialog_set_modal(dialog, TRUE);
	gtk_alert_dialog_show(dialog, GTK_WINDOW(playlistwin));
	g_object_unref(dialog);
	g_free(text);
}

static void playlistwin_set_playlist_path(const gchar *filename)
{
	g_free(cfg.playlist_path);
	cfg.playlist_path = util_filebrowser_directory_of(filename);
}

static gboolean playlistwin_save_to(const gchar *filename, gboolean pls)
{
	if (!playlist_save((char *) filename, pls))
	{
		playlistwin_save_playlist_error(filename, errno);
		return FALSE;
	}
	playlistwin_set_playlist_path(filename);
	return TRUE;
}

static GtkFileFilter *playlistwin_filter_new(const gchar *name,
					     const gchar * const *patterns)
{
	GtkFileFilter *filter = gtk_file_filter_new();
	guint i;

	gtk_file_filter_set_name(filter, name);
	for (i = 0; patterns[i]; i++)
		gtk_file_filter_add_pattern(filter, patterns[i]);
	return filter;
}

static gchar *playlistwin_save_filename(const gchar *path, gboolean pls)
{
	const gchar *slash = strrchr(path, '/');
	const gchar *base = slash ? slash + 1 : path;
	const gchar *dot = strrchr(base, '.');
	const gchar *ext = pls ? ".pls" : ".m3u";

	if (dot && dot > base &&
	    (!g_ascii_strcasecmp(dot, ".m3u") ||
	     !g_ascii_strcasecmp(dot, ".pls")))
	{
		if (!g_ascii_strcasecmp(dot, ext))
			return g_strdup(path);
		{
			gchar *stem = g_strndup(path, dot - path);
			gchar *result = g_strconcat(stem, ext, NULL);

			g_free(stem);
			return result;
		}
	}
	return g_strconcat(path, ext, NULL);
}

static void playlistwin_load_filesel_response(GObject *source,
					      GAsyncResult *result,
					      gpointer data)
{
	GFile *file;
	gchar *path;

	(void) data;
	file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(source), result, NULL);
	path = file ? g_file_get_path(file) : NULL;
	if (path && *path && !util_filebrowser_is_dir(path))
	{
		playlistwin_set_playlist_path(path);
		playlist_clear();
		mainwin_clear_song_info();
		mainwin_set_info_text();
		playlist_load(path);
	}
	g_free(path);
	g_clear_object(&file);
	playlistwin_load_filesel = NULL;
	g_object_unref(source);
}

void playlistwin_show_load_filesel(void)
{
	GtkFileDialog *dialog;
	GListStore *filters;
	GtkFileFilter *playlists, *all;

	if (playlistwin_load_filesel)
		return;

	dialog = gtk_file_dialog_new();
	playlistwin_load_filesel = dialog;
	gtk_file_dialog_set_title(dialog, _("Load playlist"));
	gtk_file_dialog_set_accept_label(dialog, _("Load"));
	gtk_file_dialog_set_modal(dialog, TRUE);
	util_filebrowser_set_dialog_folder(dialog, cfg.playlist_path);

	filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
	playlists = playlistwin_filter_new(_("Playlist files (*.m3u, *.pls)"),
					   playlist_open_patterns);
	all = playlistwin_filter_new(_("All files"), all_patterns);
	g_list_store_append(filters, playlists);
	g_list_store_append(filters, all);
	gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(filters));
	gtk_file_dialog_set_default_filter(dialog, playlists);
	g_object_unref(playlists);
	g_object_unref(all);
	g_object_unref(filters);

	gtk_file_dialog_open(dialog, GTK_WINDOW(playlistwin), NULL,
			     playlistwin_load_filesel_response, NULL);
}

struct PlaylistSaveRequest {
	GtkWidget *dialog;
	gchar *filename;
	gboolean pls;
};

G_GNUC_BEGIN_IGNORE_DEPRECATIONS

static void playlistwin_save_overwrite_response(GObject *source,
						GAsyncResult *result,
						gpointer data)
{
	struct PlaylistSaveRequest *request = data;
	GError *error = NULL;
	gint response;

	response = gtk_alert_dialog_choose_finish(GTK_ALERT_DIALOG(source),
						  result, &error);
	g_clear_error(&error);
	if (response == 1)
	{
		playlistwin_save_to(request->filename, request->pls);
		gtk_window_destroy(GTK_WINDOW(request->dialog));
	}
	g_free(request->filename);
	g_free(request);
}

static void playlistwin_save_chooser_response(GtkDialog *dialog,
					      gint response,
					      gpointer data)
{
	(void) data;

	if (response == GTK_RESPONSE_ACCEPT)
	{
		GtkFileChooser *chooser = GTK_FILE_CHOOSER(dialog);
		GtkFileFilter *selected =
			gtk_file_chooser_get_filter(chooser);
		GtkFileFilter *pls_filter =
			g_object_get_data(G_OBJECT(dialog),
					  "xmms-playlist-pls-filter");
		gboolean pls = selected && selected == pls_filter;
		GFile *file = gtk_file_chooser_get_file(chooser);
		gchar *path = file ? g_file_get_path(file) : NULL;

		g_clear_object(&file);
		if (path && *path)
		{
			gchar *filename = playlistwin_save_filename(path, pls);

			if (g_strcmp0(filename, path) != 0 &&
			    g_file_test(filename, G_FILE_TEST_EXISTS))
			{
				struct PlaylistSaveRequest *request =
					g_new0(struct PlaylistSaveRequest, 1);
				GtkAlertDialog *alert;
				gchar *detail;
				const gchar *buttons[] = {
					_("Cancel"), _("Overwrite"), NULL
				};

				request->dialog = GTK_WIDGET(dialog);
				request->filename = filename;
				request->pls = pls;
				detail = g_strdup_printf(_("%s already exists."),
							 filename);
				alert = gtk_alert_dialog_new("%s",
							     _("File exists!"));
				gtk_alert_dialog_set_detail(alert, detail);
				gtk_alert_dialog_set_buttons(alert, buttons);
				gtk_alert_dialog_set_cancel_button(alert, 0);
				gtk_alert_dialog_set_default_button(alert, 1);
				gtk_alert_dialog_choose(
					alert, GTK_WINDOW(dialog), NULL,
					playlistwin_save_overwrite_response,
					request);
				g_object_unref(alert);
				g_free(detail);
				g_free(path);
				return;
			}
			playlistwin_save_to(filename, pls);
			g_free(filename);
			gtk_window_destroy(GTK_WINDOW(dialog));
		}
		g_free(path);
		return;
	}
	gtk_window_destroy(GTK_WINDOW(dialog));
}

void playlistwin_show_save_filesel(void)
{
	GtkWidget *dialog;
	GtkFileChooser *chooser;
	GtkFileFilter *m3u, *pls;
	GFile *folder;

	if (playlistwin_save_filesel)
	{
		gtk_window_present(GTK_WINDOW(playlistwin_save_filesel));
		return;
	}

	dialog = gtk_file_chooser_dialog_new(
		_("Save playlist"), GTK_WINDOW(playlistwin),
		GTK_FILE_CHOOSER_ACTION_SAVE,
		_("_Cancel"), GTK_RESPONSE_CANCEL,
		_("_Save"), GTK_RESPONSE_ACCEPT, NULL);
	playlistwin_save_filesel = dialog;
	gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
	gtk_window_set_destroy_with_parent(GTK_WINDOW(dialog), TRUE);
	chooser = GTK_FILE_CHOOSER(dialog);
	gtk_dialog_set_default_response(GTK_DIALOG(dialog),
					GTK_RESPONSE_ACCEPT);
	gtk_file_chooser_set_current_name(chooser, "playlist.m3u");

	folder = util_filebrowser_folder_for_path(cfg.playlist_path);
	if (folder)
	{
		gtk_file_chooser_set_current_folder(chooser, folder, NULL);
		g_object_unref(folder);
	}

	m3u = playlistwin_filter_new(_("M3U playlist (*.m3u)"), m3u_patterns);
	pls = playlistwin_filter_new(_("PLS playlist (*.pls)"), pls_patterns);
	gtk_file_chooser_add_filter(chooser, m3u);
	gtk_file_chooser_add_filter(chooser, pls);
	gtk_file_chooser_set_filter(chooser, m3u);
	g_object_unref(m3u);
	g_object_set_data(G_OBJECT(dialog), "xmms-playlist-pls-filter", pls);
	g_object_unref(pls);

	g_signal_connect(dialog, "response",
			 G_CALLBACK(playlistwin_save_chooser_response), NULL);
	g_signal_connect(dialog, "destroy",
			 G_CALLBACK(playlistwin_widget_destroyed),
			 &playlistwin_save_filesel);
	gtk_window_present(GTK_WINDOW(dialog));
}

G_GNUC_END_IGNORE_DEPRECATIONS
