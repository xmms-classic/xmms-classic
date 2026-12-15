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

#ifndef XMMS_MAINWIN_DIALOGS_H
#define XMMS_MAINWIN_DIALOGS_H

#include "xmms.h"

void mainwin_jump_to_time_cb(GtkWidget * widget, GtkWidget * entry);
void mainwin_dialog_cancel_clicked(GtkWidget * button, gpointer data);
void mainwin_jump_to_time(void);
void mainwin_add_dir_handler(const gchar * dir);
void mainwin_show_dirbrowser(void);
void mainwin_url_ok_clicked(GtkWidget * w, GtkWidget * entry);
void mainwin_url_enqueue_clicked(GtkWidget * w, GtkWidget * entry);
void mainwin_show_add_url_window(void);


#endif /* XMMS_MAINWIN_DIALOGS_H */
