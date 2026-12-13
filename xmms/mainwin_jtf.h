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

#ifndef XMMS_MAINWIN_JTF_H
#define XMMS_MAINWIN_JTF_H

#include "xmms.h"
#include "mainwin_playlist_dialog.h"

void mainwin_jtf_set_qbtn_label(GtkListBox * list, GtkWidget * button);
void mainwin_jump_to_file_edit_cb(GtkWidget * widget, gpointer userdata);
void mainwin_jump_to_file_refresh(MainwinPlaylistDialog * dialog,
				  gboolean keep_scroll);
void mainwin_jump_to_file_queue_toggle(gint pos, MainwinPlaylistDialog * dialog);
void mainwin_jump_to_file_queue_cb(GtkButton * widget, gpointer userdata);
void mainwin_jump_to_file(void);


#endif /* XMMS_MAINWIN_JTF_H */
