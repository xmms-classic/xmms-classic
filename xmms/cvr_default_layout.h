/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 The XMMS Classic Authors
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

#ifndef XMMS_CVR_DEFAULT_LAYOUT_H
#define XMMS_CVR_DEFAULT_LAYOUT_H

#include <gtk/gtk.h>

void cvr_default_layout_first_run(gint scale);
void cvr_default_layout_schedule_startup(void);

GdkRectangle cvr_layout_primary_workarea(void);
GdkRectangle cvr_layout_window_workarea(GtkWidget *window);
gboolean cvr_layout_window_rect(GtkWidget *window, GdkRectangle *rect);
GtkWidget *cvr_layout_cvr_window(void);
gboolean cvr_layout_place_cvr(gint x, gint y, gint skin_w, gint skin_h);

#endif
