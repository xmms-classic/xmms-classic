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
#ifndef UTIL_FILEBROWSER_H
#define UTIL_FILEBROWSER_H

#include <gtk/gtk.h>

void util_show_filebrowser(GtkWindow *parent, gboolean play_selection);
void util_filebrowser_add_selection(GListModel *files,
				    gboolean replace_and_play);
gchar *util_filebrowser_directory_of(const gchar *path);
GFile *util_filebrowser_folder_for_path(const gchar *path);
void util_filebrowser_set_dialog_folder(GtkFileDialog *dialog,
					const gchar *path);
gboolean util_filebrowser_is_dir(const gchar *path);

#endif
