/* Resize snapping against docked window edges and the desktop work area.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "dock_snap.h"

#include <gdk/x11/gdkx.h>

#include "xmms/main.h"
#include "dock.h"

static ResizeSnapRect widget_workarea(GtkWidget *widget)
{
	GdkSurface *surface = widget && GTK_IS_NATIVE(widget) ?
		gtk_native_get_surface(GTK_NATIVE(widget)) : NULL;
	GdkDisplay *display = surface ? gdk_surface_get_display(surface) :
		gdk_display_get_default();
	GdkMonitor *monitor = NULL;
	gboolean owned = FALSE;
	GdkRectangle area = { 0, 0, 0, 0 };
	ResizeSnapRect out = { 0, 0, 0, 0 };

	if (display && surface)
		monitor = gdk_display_get_monitor_at_surface(display, surface);
	if (!monitor && display)
	{
		GListModel *monitors = gdk_display_get_monitors(display);

		if (monitors && g_list_model_get_n_items(monitors) > 0)
		{
			monitor = g_list_model_get_item(monitors, 0);
			owned = monitor != NULL;
		}
	}
	if (monitor)
	{
		if (GDK_IS_X11_MONITOR(monitor))
			gdk_x11_monitor_get_workarea(monitor, &area);
		if (area.width <= 0 || area.height <= 0)
			gdk_monitor_get_geometry(monitor, &area);
		if (owned)
			g_object_unref(monitor);
	}
	if (area.width > 0 && area.height > 0)
	{
		out.x = area.x;
		out.y = area.y;
		out.width = area.width;
		out.height = area.height;
	}
	return out;
}

static void collect_targets(GtkWidget *self, GArray *targets)
{
	gboolean have_bounds = FALSE;
	ResizeSnapRect bounds = { 0, 0, 0, 0 };
	ResizeSnapRect workarea;
	GList *node;

	for (node = dock_window_list; node; node = node->next)
	{
		GtkWidget *w = GTK_WIDGET(node->data);
		ResizeSnapRect rect;
		gint right, bottom;

		if (!w || w == self || !gtk_widget_get_visible(w))
			continue;
		dock_get_widget_pos(w, &rect.x, &rect.y);
		dock_get_widget_size(w, &rect.width, &rect.height);
		if (rect.width <= 0 || rect.height <= 0)
			continue;
		g_array_append_val(targets, rect);
		right = rect.x + rect.width;
		bottom = rect.y + rect.height;
		if (!have_bounds)
		{
			bounds = rect;
			have_bounds = TRUE;
		}
		else
		{
			gint max_right = bounds.x + bounds.width;
			gint max_bottom = bounds.y + bounds.height;

			bounds.x = MIN(bounds.x, rect.x);
			bounds.y = MIN(bounds.y, rect.y);
			if (right > max_right)
				max_right = right;
			if (bottom > max_bottom)
				max_bottom = bottom;
			bounds.width = max_right - bounds.x;
			bounds.height = max_bottom - bounds.y;
		}
	}
	if (have_bounds)
		g_array_append_val(targets, bounds);
	workarea = widget_workarea(self);
	if (workarea.width > 0 && workarea.height > 0)
		g_array_append_val(targets, workarea);
}

void dock_snap_resize(GtkWidget *widget, gint scale,
		      gint start_w, gint start_h,
		      gdouble raw_w, gdouble raw_h,
		      const ResizeSnapAxis *xspec,
		      const ResizeSnapAxis *yspec,
		      gboolean stepped,
		      gint *out_w, gint *out_h)
{
	GArray *targets = NULL;
	const ResizeSnapRect *rects = NULL;
	guint n_targets = 0;
	gint origin_x = 0, origin_y = 0;
	gint snap_distance = (gint) cfg.snap_distance;

	if (cfg.snap_windows && snap_distance > 0 && widget)
	{
		dock_get_widget_pos(widget, &origin_x, &origin_y);
		targets = g_array_new(FALSE, FALSE, sizeof(ResizeSnapRect));
		collect_targets(widget, targets);
		n_targets = targets->len;
		rects = (const ResizeSnapRect *) targets->data;
	}
	if (out_w)
	{
		*out_w = resize_snap_resolve_axis(
			rects, n_targets, cfg.snap_windows, snap_distance,
			RESIZE_SNAP_AXIS_WIDTH, scale, origin_x,
			raw_w, start_w, xspec, stepped);
	}
	if (out_h)
	{
		*out_h = resize_snap_resolve_axis(
			rects, n_targets, cfg.snap_windows, snap_distance,
			RESIZE_SNAP_AXIS_HEIGHT, scale, origin_y,
			raw_h, start_h, yspec, stepped);
	}
	if (targets)
		g_array_free(targets, TRUE);
}
