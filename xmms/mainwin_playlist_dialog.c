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
#include "jtf_view.h"
#include "mainwin_queue.h"

static void dialog_playlist_list_changed(gpointer userdata)
{
	MainwinPlaylistDialog *dialog = userdata;

	if (dialog->search_view)
		jtf_search_view_refresh(dialog->search_view, TRUE);
	if (dialog->queue_list)
		mainwin_queue_manager_queue_refresh(dialog);
}

MainwinPlaylistDialog *mainwin_playlist_dialog_new(GtkWindow * window,
						   GtkWidget * entry,
						   JtfSearchView * search_view)
{
	MainwinPlaylistDialog *dialog = g_new0(MainwinPlaylistDialog, 1);

	dialog->window = window;
	dialog->entry = entry;
	dialog->search_view = search_view;
	dialog->playlist_listener_id = playlist_notify_add_list_listener(
		dialog_playlist_list_changed, dialog);
	return dialog;
}

void mainwin_playlist_dialog_destroyed(GtkWidget * window, gpointer userdata)
{
	MainwinPlaylistDialog *dialog = userdata;

	(void) window;
	dialog->window = NULL;
	playlist_notify_remove_list_listener(dialog->playlist_listener_id);
	dialog->playlist_listener_id = 0;
	if (dialog->search_view)
	{
		jtf_search_view_free(dialog->search_view);
		dialog->search_view = NULL;
	}
	g_free(dialog);
}

static gboolean dialog_widget_is_queue(MainwinPlaylistDialog * dialog,
				       GtkWidget * widget)
{
	return dialog->queue_list &&
		widget == GTK_WIDGET(dialog->queue_list);
}

static void dialog_move_selection(MainwinPlaylistDialog * dialog,
				  GtkWidget * widget, gint step)
{
	if (dialog_widget_is_queue(dialog, widget))
		mainwin_list_move_selection(dialog->queue_list, step);
	else if (dialog->search_view)
		jtf_search_view_move_selection(dialog->search_view, step);
}

static gboolean widget_is_empty_entry(GtkWidget * widget)
{
	return GTK_IS_EDITABLE(widget) &&
		gtk_editable_get_text(GTK_EDITABLE(widget))[0] == '\0';
}

void mainwin_playlist_dialog_entry_activate(GtkEntry * entry, gpointer userdata)
{
	MainwinPlaylistDialog *dialog = userdata;

	(void) entry;
	if (dialog && dialog->window && dialog->search_activate)
		dialog->search_activate(dialog);
}

gboolean mainwin_playlist_dialog_keypress(GtkWidget * widget,
					  WidgetEvent * event,
					  gpointer userdata)
{
	MainwinPlaylistDialog *dialog = userdata;

	if (!event || !dialog)
		return FALSE;

	switch (event->keyval)
	{
		case GDK_KEY_Escape:
			gtk_window_destroy(dialog->window);
			return TRUE;
		case GDK_KEY_Return:
			if (dialog_widget_is_queue(dialog, widget))
				return TRUE;
			if (widget == dialog->entry ||
			    (dialog->search_view &&
			     widget == jtf_search_view_widget(dialog->search_view)))
				return FALSE;
			if (dialog->search_activate)
				dialog->search_activate(dialog);
			return TRUE;
		case GDK_KEY_Up:
			dialog_move_selection(dialog, widget, -1);
			return TRUE;
		case GDK_KEY_Down:
			dialog_move_selection(dialog, widget, 1);
			return TRUE;
		case GDK_KEY_Page_Up:
			dialog_move_selection(dialog, widget,
					      -MAINWIN_LIST_PAGE);
			return TRUE;
		case GDK_KEY_Page_Down:
			dialog_move_selection(dialog, widget,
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
