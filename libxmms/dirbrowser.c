/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2002  Haavard Kvaalen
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

#include "config.h"
#include "dirbrowser.h"
#include "../xmms/i18n.h"

#include <gtk/gtk.h>

struct DirBrowserRequest {
	XmmsDirBrowserCallback callback;
	gboolean multiple;
};

struct LegacyDirBrowserData {
	void (*handler)(gchar *);
};

static GtkFileDialog *dir_browser_dialog = NULL;

static GFile *dir_browser_folder_for_path(const gchar *path)
{
	GFile *folder = NULL;
	gchar *dir;

	if (!path || !*path)
		return NULL;

	if (g_file_test(path, G_FILE_TEST_IS_DIR))
		return g_file_new_for_path(path);

	dir = g_path_get_dirname(path);
	if (g_file_test(dir, G_FILE_TEST_IS_DIR))
		folder = g_file_new_for_path(dir);
	g_free(dir);
	return folder;
}

static void dir_browser_set_folder(GtkFileDialog *dialog, const gchar *path)
{
	GFile *folder = dir_browser_folder_for_path(path);

	if (folder)
	{
		gtk_file_dialog_set_initial_folder(dialog, folder);
		g_object_unref(folder);
	}
}

static void dir_browser_emit_folder(struct DirBrowserRequest *request,
				    GFile *folder)
{
	gchar *path = folder ? g_file_get_path(folder) : NULL;

	if (path && request->callback)
		request->callback(path);
	g_free(path);
}

static void dir_browser_folder_finished(GObject *source, GAsyncResult *result,
					gpointer data)
{
	struct DirBrowserRequest *request = data;

	if (request->multiple)
	{
		GListModel *folders =
			gtk_file_dialog_select_multiple_folders_finish(
				GTK_FILE_DIALOG(source), result, NULL);
		guint i, n;

		dir_browser_dialog = NULL;
		if (folders)
		{
			n = g_list_model_get_n_items(folders);
			for (i = 0; i < n; i++)
			{
				GFile *folder = g_list_model_get_item(folders,
								      i);

				dir_browser_emit_folder(request, folder);
				g_clear_object(&folder);
			}
			g_object_unref(folders);
		}
	}
	else
	{
		GFile *folder = gtk_file_dialog_select_folder_finish(
			GTK_FILE_DIALOG(source), result, NULL);

		dir_browser_dialog = NULL;
		dir_browser_emit_folder(request, folder);
		g_clear_object(&folder);
	}
	g_free(request);
	g_object_unref(source);
}

void xmms_show_dir_browser(GtkWindow *parent, const gchar *title,
			   const gchar *current_path, gboolean multiple,
			   XmmsDirBrowserCallback callback)
{
	GtkFileDialog *dialog;
	struct DirBrowserRequest *request;

	if (dir_browser_dialog)
		return;

	dialog = gtk_file_dialog_new();
	dir_browser_dialog = dialog;
	gtk_file_dialog_set_title(dialog, title ? title : _("Select directory"));
	gtk_file_dialog_set_accept_label(dialog, _("Select"));
	gtk_file_dialog_set_modal(dialog, TRUE);
	dir_browser_set_folder(dialog, current_path);

	request = g_new0(struct DirBrowserRequest, 1);
	request->callback = callback;
	request->multiple = multiple;
	if (multiple)
		gtk_file_dialog_select_multiple_folders(
			dialog, parent, NULL, dir_browser_folder_finished,
			request);
	else
		gtk_file_dialog_select_folder(dialog, parent, NULL,
					      dir_browser_folder_finished,
					      request);
}

G_GNUC_BEGIN_IGNORE_DEPRECATIONS

static void dir_browser_legacy_response(GtkDialog *dialog, gint response,
					gpointer data)
{
	struct LegacyDirBrowserData *legacy = data;

	if (response == GTK_RESPONSE_ACCEPT)
	{
		GListModel *files =
			gtk_file_chooser_get_files(GTK_FILE_CHOOSER(dialog));
		guint i, n = files ? g_list_model_get_n_items(files) : 0;

		for (i = 0; i < n; i++)
		{
			GFile *file = g_list_model_get_item(files, i);
			gchar *path = file ? g_file_get_path(file) : NULL;

			if (path && legacy->handler)
				legacy->handler(path);
			g_free(path);
			g_clear_object(&file);
		}
		g_clear_object(&files);
	}
	gtk_window_destroy(GTK_WINDOW(dialog));
}

GtkWidget *xmms_create_dir_browser(char *title, char *current_path,
				   GtkSelectionMode mode,
				   void (*handler) (char *))
{
	GtkWidget *dialog;
	GtkFileChooser *chooser;
	struct LegacyDirBrowserData *legacy;
	GFile *folder;

	dialog = gtk_file_chooser_dialog_new(
		title, NULL, GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
		_("_Cancel"), GTK_RESPONSE_CANCEL,
		_("_Select"), GTK_RESPONSE_ACCEPT, NULL);
	chooser = GTK_FILE_CHOOSER(dialog);
	gtk_window_set_modal(GTK_WINDOW(dialog), TRUE);
	gtk_dialog_set_default_response(GTK_DIALOG(dialog),
					GTK_RESPONSE_ACCEPT);

	if (mode == GTK_SELECTION_MULTIPLE)
		gtk_file_chooser_set_select_multiple(chooser, TRUE);

	folder = dir_browser_folder_for_path(current_path);
	if (folder)
	{
		gtk_file_chooser_set_current_folder(chooser, folder, NULL);
		g_object_unref(folder);
	}

	legacy = g_new0(struct LegacyDirBrowserData, 1);
	legacy->handler = handler;
	g_object_set_data_full(G_OBJECT(dialog), "xmms-dirbrowser-handler",
			       legacy, g_free);
	g_signal_connect(dialog, "response",
			 G_CALLBACK(dir_browser_legacy_response), legacy);
	return dialog;
}

G_GNUC_END_IGNORE_DEPRECATIONS
