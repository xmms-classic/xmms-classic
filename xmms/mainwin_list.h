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

#ifndef XMMS_MAINWIN_LIST_H
#define XMMS_MAINWIN_LIST_H

#include "xmms.h"

#define MAINWIN_LIST_PAGE 10

typedef enum
{
	MAINWIN_LIST_PLAYLIST_POSITION,
	MAINWIN_LIST_QUEUE_POSITION
} MainwinListColumn;

typedef struct
{
	gint pos;
	const gchar *queue;
	const gchar *title;
} MainwinListEntry;

void mainwin_list_entry_free(gpointer data);
MainwinListEntry *mainwin_list_entry_new(gint pos, const gchar * queue,
					 const gchar * title);
GPtrArray *mainwin_list_entries_from_snapshot(const GPtrArray * rows,
					      const GArray * positions,
					      MainwinListColumn column);
gint mainwin_list_row_pos(GtkListBoxRow * row);
GtkListBoxRow *mainwin_list_row_new(const gchar * queue,
				    const gchar * title, gint pos);
GtkScrolledWindow *mainwin_list_scrolled(GtkListBox * list);
gdouble mainwin_list_scroll_value(GtkListBox * list);
void mainwin_list_scroll_restore(GtkListBox * list, gdouble value,
				 gboolean clamp_bottom);
/* Rebuild list from entries, reselecting the entry whose pos is row_pos. */
void mainwin_list_fill(GtkListBox * list, GPtrArray * entries,
		       gint row_pos);
void mainwin_list_scroll_into_view(GtkListBox * list);
void mainwin_list_move_selection(GtkListBox * list, gint step);
gint mainwin_list_entry_compare(gconstpointer a, gconstpointer b);


#endif /* XMMS_MAINWIN_LIST_H */
