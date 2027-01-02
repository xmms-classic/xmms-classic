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
#ifndef UTIL_SCALE_H
#define UTIL_SCALE_H

#include <gtk/gtk.h>

#define XMMS_DEFAULT_DPI 96
#define XMMS_MAX_SANE_DPI 4096
#define XMMS_HIDPI_DOUBLE_DPI 144
#define XMMS_SKIN_BASE_WIDTH 2560
#define XMMS_SKIN_BASE_HEIGHT 1440
#define XMMS_SKIN_MAX_SCALE 3
#define XMMS_FIRST_RUN_PLAYLIST_WIDTH 550

gint util_xft_dpi_parse(const gchar *value);
gint util_xft_dpi_from_rdb(const gchar *rdb);
gint util_get_xft_dpi(void);
gint util_skin_scale_for_dpi(gint dpi);
gdouble util_skin_coefficient_for_resolution(gint width, gint height);
gint util_skin_scale_for_coefficient(gdouble coefficient);
gint util_skin_scale_for_display(gint width, gint height, gint dpi);
GdkRectangle util_monitor_device_workarea(GdkMonitor *monitor,
					  GdkRectangle *bounds);
gint util_device_scale(void);
gint util_to_logical(gint device_px);
gdouble util_to_logical_scale(gdouble skin_scale);
void util_set_default_window_size(GtkWindow *window, gint device_width,
				  gint device_height);

#endif
