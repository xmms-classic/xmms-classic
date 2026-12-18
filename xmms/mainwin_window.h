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

#ifndef XMMS_MAINWIN_WINDOW_H
#define XMMS_MAINWIN_WINDOW_H

#include "xmms.h"

void mainwin_set_enlarged(gboolean enlarged);
void mainwin_raise_widget(GtkWidget * widget);
void mainwin_show_all_windows(void);
void mainwin_show_skinned_windows(void);
void player_apply_shade(SkinnedWindow * sw, gboolean shaded);
void player_paint_bg(SkinnedWindow * sw, cairo_t * cr);
void mainwin_vis_set_active_vis(gint new_vis);
void mainwin_vis_set_refresh(RefreshRate rate);
void mainwin_vis_set_afalloff(FalloffSpeed speed);
void mainwin_vis_set_pfalloff(FalloffSpeed speed);
void mainwin_vis_set_analyzer_mode(AnalyzerMode mode);
void mainwin_vis_set_analyzer_type(AnalyzerType mode);
void mainwin_vis_set_type_menu_cb(VisType mode);
void mainwin_menubtn_cb(void);
void mainwin_minimize_cb(void);
void mainwin_destroy(GtkWidget * widget, gpointer data);
void draw_mainwin_titlebar(int focus);
void mainwin_restore_background(gint x, gint y, gint width, gint height);
gboolean mainwin_drop(GtkDropTarget * target, const GValue * value,
		      gdouble x, gdouble y, gpointer user_data);


#endif /* XMMS_MAINWIN_WINDOW_H */
