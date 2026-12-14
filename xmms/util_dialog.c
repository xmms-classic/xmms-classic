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
#include "util_dialog.h"

#include <gdk/gdkkeysyms.h>

#include "i18n.h"
#include "widget.h"
#include "xmms.h"

#include <stdarg.h>

void util_set_cursor(GtkWidget *window)
{
	static GdkCursor *cursor;

	if (!window)
	{
		if (cursor)
		{
			g_object_unref(cursor);
			cursor = NULL;
		}
		return;
	}
	if (!cursor)
		cursor = gdk_cursor_new_from_name("left_ptr", NULL);
	if (!cursor)
		return;
	gtk_widget_set_cursor(window, cursor);
}

gboolean util_dialog_keypress_cb(GtkWidget *w, WidgetEvent *event, gpointer data)
{
	if (event && event->keyval == GDK_KEY_Escape)
	{
		gtk_window_destroy(GTK_WINDOW(w));
		return TRUE;
	}

	return FALSE;
}

void util_error_dialog(const gchar *title, const gchar *format, ...)
{
	GtkWidget *window, *box;
	GtkWidget *label, *close;
	gchar *text;
	va_list args;

	va_start(args, format);
	text = g_strdup_vprintf(format, args);
	va_end(args);

	window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(window), title);
	gtk_window_set_resizable(GTK_WINDOW(window), FALSE);
	gtk_window_set_transient_for(GTK_WINDOW(window),
				     GTK_WINDOW(mainwin));
	gtk_window_set_destroy_with_parent(GTK_WINDOW(window), TRUE);

	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
	gtk_widget_set_margin_top(box, 10);
	gtk_widget_set_margin_bottom(box, 10);
	gtk_widget_set_margin_start(box, 10);
	gtk_widget_set_margin_end(box, 10);
	gtk_window_set_child(GTK_WINDOW(window), box);

	label = gtk_label_new(text);
	gtk_label_set_wrap(GTK_LABEL(label), TRUE);
	gtk_box_append(GTK_BOX(box), label);
	g_free(text);

	close = gtk_button_new_with_label(_("Close"));
	g_signal_connect_swapped(close, "clicked",
				 G_CALLBACK(gtk_window_destroy), window);
	gtk_box_append(GTK_BOX(box), close);
	gtk_window_set_default_widget(GTK_WINDOW(window), close);

	gtk_window_present(GTK_WINDOW(window));
}
