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
#include "util_scale.h"

#include <gdk/x11/gdkx.h>
#include <X11/Xlib.h>
#include <X11/Xresource.h>

gint util_xft_dpi_parse(const gchar *value)
{
	gdouble dpi;
	gchar *end;
	gchar *trimmed;
	gboolean usable;

	if (value == NULL)
		return XMMS_DEFAULT_DPI;

	trimmed = g_strstrip(g_strdup(value));
	dpi = g_ascii_strtod(trimmed, &end);
	usable = (end != trimmed && *end == '\0' &&
		  dpi > 0 && dpi <= XMMS_MAX_SANE_DPI);
	g_free(trimmed);

	if (!usable)
		return XMMS_DEFAULT_DPI;

	return (gint) (dpi + 0.5);
}

gint util_xft_dpi_from_rdb(const gchar *rdb)
{
	XrmDatabase database;
	gchar *type;
	XrmValue value;
	gint dpi = XMMS_DEFAULT_DPI;

	if (rdb == NULL)
		return dpi;

	XrmInitialize();
	database = XrmGetStringDatabase((char *) rdb);
	if (database != NULL)
	{
		if (XrmGetResource(database, "Xft.dpi", "Xft.Dpi",
				   &type, &value) &&
		    value.addr != NULL && value.size > 0)
			dpi = util_xft_dpi_parse(value.addr);
		XrmDestroyDatabase(database);
	}

	return dpi;
}

gint util_get_xft_dpi(void)
{
	Display *display;
	gint dpi;

	display = XOpenDisplay(NULL);
	if (display == NULL)
		return XMMS_DEFAULT_DPI;
	dpi = util_xft_dpi_from_rdb(XResourceManagerString(display));
	XCloseDisplay(display);

	return dpi;
}

gdouble util_skin_coefficient_for_resolution(gint width, gint height)
{
	gdouble by_width = width / (gdouble) XMMS_SKIN_BASE_WIDTH;
	gdouble by_height = height / (gdouble) XMMS_SKIN_BASE_HEIGHT;

	return MIN(by_width, by_height);
}

gint util_skin_scale_for_coefficient(gdouble coefficient)
{
	gint scale = (gint) (coefficient + 0.5);

	return CLAMP(scale, 1, XMMS_SKIN_MAX_SCALE);
}

gint util_skin_scale_for_dpi(gint dpi)
{
	return util_skin_scale_for_coefficient(dpi / (gdouble) XMMS_DEFAULT_DPI);
}

gint util_skin_scale_for_display(gint width, gint height, gint dpi)
{
	gdouble resolution = util_skin_coefficient_for_resolution(width, height);
	gdouble by_dpi = dpi / (gdouble) XMMS_DEFAULT_DPI;

	return util_skin_scale_for_coefficient(MAX(resolution, by_dpi));
}

static GdkRectangle device_rect(GdkRectangle r, gint scale)
{
	return (GdkRectangle){r.x * scale, r.y * scale,
			      r.width * scale, r.height * scale};
}

GdkRectangle util_monitor_device_workarea(GdkMonitor *monitor,
					  GdkRectangle *bounds)
{
	GdkRectangle geometry, area = {0};
	gboolean x11 = GDK_IS_X11_MONITOR(monitor);
	gint scale = 1;

	gdk_monitor_get_geometry(monitor, &geometry);
	if (x11) {
		/* X11 positions and sizes use root pixels, unlike GDK rectangles. */
		scale = gdk_monitor_get_scale_factor(monitor);
		gdk_x11_monitor_get_workarea(monitor, &area);
	}
	if (area.width <= 0 || area.height <= 0)
		area = geometry;
	if (bounds)
		*bounds = device_rect(geometry, scale);
	return device_rect(area, scale);
}

gint util_device_scale(void)
{
	GdkDisplay *display = gdk_display_get_default();
	GListModel *monitors;
	GdkMonitor *monitor;
	gint scale;

	if (!display)
		return 1;
	monitors = gdk_display_get_monitors(display);
	if (g_list_model_get_n_items(monitors) == 0)
		return 1;
	monitor = g_list_model_get_item(monitors, 0);
	if (!monitor)
		return 1;
	scale = gdk_monitor_get_scale_factor(monitor);
	g_object_unref(monitor);
	return MAX(scale, 1);
}

gint util_to_logical(gint device_px)
{
	return device_px / util_device_scale();
}

gdouble util_to_logical_scale(gdouble skin_scale)
{
	return skin_scale / util_device_scale();
}

void util_set_default_window_size(GtkWindow *window, gint device_width,
				  gint device_height)
{
	gtk_window_set_default_size(window, util_to_logical(device_width),
				    util_to_logical(device_height));
}
