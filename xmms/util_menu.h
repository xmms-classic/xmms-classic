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
#ifndef UTIL_MENU_H
#define UTIL_MENU_H

#include <gtk/gtk.h>

#include "i18n.h"

#define UTIL_MENU_HOVER_DELAY_MS 200

void util_move_popup_window(GtkWidget *window, gint x, gint y);
void util_show_popup_window_at(GtkWidget *window, gint x, gint y);
void util_menu_popup(GMenu * menu, guint x_root, guint y_root);
GtkEventController *util_menu_install_dismissal(GtkWidget *widget,
					       GtkWidget *root);
void util_menu_present(GtkWidget * parent, GtkWidget * popover,
		       guint x_root, guint y_root);
GtkWidget *util_menu_flyout_new(GMenuModel *model, GActionGroup *actions);
void util_menu_popup_flyout(GtkWidget ** slot, GMenuModel * model,
			    GtkWidget * parent, GActionGroup * actions,
			    guint x_root, guint y_root);
void util_menu_set_action_group(const gchar * prefix, GActionGroup * group);

#if ENABLE_NLS
    gchar* util_menu_translate(const gchar *path, gpointer func_data);
#else
#   define util_menu_translate NULL
#endif

#endif
