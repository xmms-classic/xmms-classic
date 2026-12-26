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

#ifndef XMMS_MAINWIN_PLAYLIST_DIALOG_H
#define XMMS_MAINWIN_PLAYLIST_DIALOG_H

#include "xmms.h"

typedef struct _MainwinPlaylistDialog MainwinPlaylistDialog;
typedef struct _JtfSearchView JtfSearchView;

struct _MainwinPlaylistDialog
{
	GtkWindow *window;
	GtkWidget *entry;
	JtfSearchView *search_view;
	GtkListBox *queue_list;
	GtkWidget *queue_button;
	guint playlist_listener_id;
	void (*search_activate) (MainwinPlaylistDialog * dialog);
	void (*queue_remove) (MainwinPlaylistDialog * dialog);
};

MainwinPlaylistDialog *mainwin_playlist_dialog_new(GtkWindow * window,
						   GtkWidget * entry,
						   JtfSearchView * search_view);
void mainwin_playlist_dialog_destroyed(GtkWidget * window,
				       gpointer userdata);
gboolean mainwin_playlist_dialog_keypress(GtkWidget * widget,
					  WidgetEvent * event,
					  gpointer userdata);
void mainwin_playlist_dialog_entry_activate(GtkEntry * entry,
					    gpointer userdata);

#endif /* XMMS_MAINWIN_PLAYLIST_DIALOG_H */
