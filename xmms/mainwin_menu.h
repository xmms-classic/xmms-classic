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

#ifndef XMMS_MAINWIN_MENU_H
#define XMMS_MAINWIN_MENU_H

#include "xmms.h"
#include "mainwin_menu_table.h"

void mainwin_menu_create_row(void);
GSimpleActionGroup *mainwin_menu_action_group(void);
void mainwin_menu_set_action_group(GSimpleActionGroup *group);
void mainwin_menu_register_item(const MainwinMenuEntry *entry);
gboolean mainwin_menu_get_checked(const gchar * id);
void mainwin_menu_sync_checked(const gchar * id, gboolean checked);
void mainwin_menu_sync_radio(const gchar * id, gint item_value);
void mainwin_widget_destroyed(GtkWidget * widget, gpointer data);
void mainwin_install_accelerators(GtkWidget * window);
gboolean mainwin_menu_inside(gint x, gint y);


#endif /* XMMS_MAINWIN_MENU_H */
