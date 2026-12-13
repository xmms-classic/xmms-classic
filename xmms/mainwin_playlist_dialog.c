/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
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

#include "main_internal.h"

MainwinPlaylistDialog *mainwin_playlist_dialog_new(GtkWindow * window,
						   GtkWidget * entry,
						   GtkListBox * search_list)
{
	MainwinPlaylistDialog *dialog = g_new0(MainwinPlaylistDialog, 1);

	dialog->window = window;
	dialog->entry = entry;
	dialog->search_list = search_list;
	return dialog;
}

void mainwin_playlist_dialog_destroyed(GtkWidget * window, gpointer userdata)
{
	MainwinPlaylistDialog *dialog = userdata;

	dialog->window = NULL;
	g_free(dialog);
}

static GtkListBox *dialog_active_list(MainwinPlaylistDialog * dialog,
				      GtkWidget * widget)
{
	if (dialog->queue_list && widget == GTK_WIDGET(dialog->queue_list))
		return dialog->queue_list;
	return dialog->search_list;
}

static gboolean widget_is_empty_entry(GtkWidget * widget)
{
	return GTK_IS_EDITABLE(widget) &&
		gtk_editable_get_text(GTK_EDITABLE(widget))[0] == '\0';
}

gboolean mainwin_playlist_dialog_keypress(GtkWidget * widget,
					  WidgetEvent * event,
					  gpointer userdata)
{
	MainwinPlaylistDialog *dialog = userdata;
	GtkListBox *list;

	if (!event || !dialog)
		return FALSE;

	switch (event->keyval)
	{
		case GDK_KEY_Escape:
			gtk_window_destroy(dialog->window);
			return TRUE;
		case GDK_KEY_Return:
			list = dialog_active_list(dialog, widget);
			if (list != dialog->queue_list &&
			    dialog->search_activate)
				dialog->search_activate(dialog);
			return TRUE;
		case GDK_KEY_Up:
			mainwin_list_move_selection(dialog_active_list(dialog,
								       widget),
						    -1);
			return TRUE;
		case GDK_KEY_Down:
			mainwin_list_move_selection(dialog_active_list(dialog,
								       widget),
						    1);
			return TRUE;
		case GDK_KEY_Page_Up:
			mainwin_list_move_selection(dialog_active_list(dialog,
								       widget),
						    -MAINWIN_LIST_PAGE);
			return TRUE;
		case GDK_KEY_Page_Down:
			mainwin_list_move_selection(dialog_active_list(dialog,
								       widget),
						    MAINWIN_LIST_PAGE);
			return TRUE;
		case GDK_KEY_BackSpace:
		case GDK_KEY_Delete:
			if (dialog->queue_list &&
			    widget == GTK_WIDGET(dialog->queue_list) &&
			    dialog->queue_remove)
			{
				dialog->queue_remove(dialog);
				return TRUE;
			}
			return widget_is_empty_entry(widget);
		default:
			return FALSE;
	}
}
