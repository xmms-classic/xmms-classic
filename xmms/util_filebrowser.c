/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2001  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2006  Haavard Kvaalen <havardk@xmms.org>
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
#include "util_filebrowser.h"

#include <string.h>
#include <sys/stat.h>

#include "xmms.h"

static GtkFileDialog *filebrowser_dialog = NULL;

static const gchar *const audio_patterns[] = {
	"*.mp3", "*.MP3", "*.mp2", "*.MP2",
	"*.ogg", "*.OGG", "*.wav", "*.WAV",
	"*.mod", "*.MOD", "*.xm", "*.XM",
	"*.s3m", "*.S3M", "*.it", "*.IT",
	"*.669", "*.amf", "*.AMF",
	"*.dsm", "*.DSM", "*.far", "*.FAR",
	"*.gdm", "*.GDM", "*.imf", "*.IMF",
	"*.m15", "*.M15", "*.med", "*.MED",
	"*.mtm", "*.MTM", "*.stm", "*.STM",
	"*.stx", "*.STX", "*.ult", "*.ULT",
	"*.uni", "*.UNI", "*.cda", "*.CDA",
	NULL
};

gboolean util_filebrowser_is_dir(const gchar *path)
{
	struct stat buf;

	if (!path || !*path)
		return TRUE;
	return stat(path, &buf) == 0 && S_ISDIR(buf.st_mode);
}

gchar *util_filebrowser_directory_of(const gchar *path)
{
	gchar *dir = g_path_get_dirname(path);
	gchar *with_slash;

	if (g_str_has_suffix(dir, "/"))
		return dir;
	with_slash = g_strconcat(dir, "/", NULL);
	g_free(dir);
	return with_slash;
}

void util_filebrowser_add_selection(GListModel *files,
				    gboolean replace_and_play)
{
	GPtrArray *paths;
	guint i, n;

	if (!files)
		return;

	paths = g_ptr_array_new_with_free_func(g_free);
	n = g_list_model_get_n_items(files);
	for (i = 0; i < n; i++)
	{
		GFile *file = g_list_model_get_item(files, i);
		gchar *path = file ? g_file_get_path(file) : NULL;

		if (path && *path)
			g_ptr_array_add(paths, path);
		else
			g_free(path);
		g_clear_object(&file);
	}
	if (paths->len == 0)
	{
		g_ptr_array_unref(paths);
		return;
	}

	g_free(cfg.filesel_path);
	cfg.filesel_path = util_filebrowser_directory_of(paths->pdata[0]);

	if (replace_and_play)
		playlist_clear();
	for (i = 0; i < paths->len; i++)
		playlist_add((gchar *) paths->pdata[i]);
	playlistwin_update_list();
	if (replace_and_play)
		playlist_play();

	g_ptr_array_unref(paths);
}

static GtkFileFilter *filebrowser_audio_filter_new(void)
{
	GtkFileFilter *filter = gtk_file_filter_new();
	guint i;

	gtk_file_filter_set_name(filter, _("Audio files"));
	gtk_file_filter_add_mime_type(filter, "audio/*");
	for (i = 0; audio_patterns[i]; i++)
		gtk_file_filter_add_pattern(filter, audio_patterns[i]);
	return filter;
}

GFile *util_filebrowser_folder_for_path(const gchar *path)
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


void util_filebrowser_set_dialog_folder(GtkFileDialog *dialog,
					const gchar *path)
{
	GFile *folder = util_filebrowser_folder_for_path(path);

	if (folder)
	{
		gtk_file_dialog_set_initial_folder(dialog, folder);
		g_object_unref(folder);
	}
}

static void filebrowser_open_finished(GObject *source, GAsyncResult *result,
				      gpointer data)
{
	GListModel *files;
	gboolean play = GPOINTER_TO_INT(data);

	files = gtk_file_dialog_open_multiple_finish(GTK_FILE_DIALOG(source),
						     result, NULL);
	if (files)
	{
		util_filebrowser_add_selection(files, play);
		g_object_unref(files);
	}
	filebrowser_dialog = NULL;
	g_object_unref(source);
}

void util_show_filebrowser(GtkWindow *parent, gboolean play_selection)
{
	GtkFileDialog *dialog;
	GListStore *filters;
	GtkFileFilter *audio, *all;

	if (filebrowser_dialog)
		return;

	dialog = gtk_file_dialog_new();
	filebrowser_dialog = dialog;
	gtk_file_dialog_set_title(dialog,
				  play_selection ? _("Play files") : _("Add files"));
	gtk_file_dialog_set_accept_label(dialog,
					 play_selection ? _("Play") : _("Add"));
	gtk_file_dialog_set_modal(dialog, TRUE);
	util_filebrowser_set_dialog_folder(dialog, cfg.filesel_path);

	filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
	audio = filebrowser_audio_filter_new();
	all = gtk_file_filter_new();
	gtk_file_filter_set_name(all, _("All files"));
	gtk_file_filter_add_pattern(all, "*");
	g_list_store_append(filters, audio);
	g_list_store_append(filters, all);
	gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(filters));
	gtk_file_dialog_set_default_filter(dialog, audio);
	g_object_unref(audio);
	g_object_unref(all);
	g_object_unref(filters);

	gtk_file_dialog_open_multiple(dialog, parent, NULL,
				      filebrowser_open_finished,
				      GINT_TO_POINTER(play_selection));
}
