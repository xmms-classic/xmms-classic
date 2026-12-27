/* Resize snapping against docked window edges and the desktop work area.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef XMMS_DOCK_SNAP_H
#define XMMS_DOCK_SNAP_H

#include <gtk/gtk.h>

#include "resize_snap.h"

void dock_snap_begin_resize(GtkWidget *widget);
void dock_snap_shift_neighbors(GtkWidget *widget, gint old_w, gint old_h,
			       gint new_w, gint new_h);
void dock_snap_resize(GtkWidget *widget, gint scale,
		      gint start_w, gint start_h,
		      gdouble raw_w, gdouble raw_h,
		      const ResizeSnapAxis *xspec,
		      const ResizeSnapAxis *yspec,
		      gboolean stepped,
		      gint *out_w, gint *out_h);

#endif
