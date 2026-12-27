/* Plain link stubs for the CoverViewerXP resize benchmark executable.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <gtk/gtk.h>
#include "xmms/local_actions.h"
#include "xmms/widget.h"
#include "xmms/skinnedwin.h"
#include "xmms/skin.h"
#include "xmms/util_scale.h"
#include "xmms/vis.h"
#include "xmms/dock_snap.h"
#include "xmms/main.h"

Config cfg = { .save_window_position = TRUE };

void dock_snap_shift_neighbors(GtkWidget *widget, gint old_w, gint old_h,
			       gint new_w, gint new_h)
{
	(void) widget;
	(void) old_w;
	(void) old_h;
	(void) new_w;
	(void) new_h;
}

void dock_snap_resize(GtkWidget *widget, gint scale,
		      gint start_w, gint start_h,
		      gdouble raw_w, gdouble raw_h,
		      const ResizeSnapAxis *xspec,
		      const ResizeSnapAxis *yspec,
		      gboolean stepped,
		      gint *out_w, gint *out_h)
{
	gint snap_distance = (gint) cfg.snap_distance;

	(void) widget;
	if (out_w)
	{
		*out_w = resize_snap_resolve_axis(
			NULL, 0, cfg.snap_windows, snap_distance,
			RESIZE_SNAP_AXIS_WIDTH, scale, 0, raw_w, start_w,
			xspec, stepped);
	}
	if (out_h)
	{
		*out_h = resize_snap_resolve_axis(
			NULL, 0, cfg.snap_windows, snap_distance,
			RESIZE_SNAP_AXIS_HEIGHT, scale, 0, raw_h, start_h,
			yspec, stepped);
	}
}
Skin *skin = NULL;

gint util_to_logical(gint device_px)
{
	return device_px;
}

gdouble util_to_logical_scale(gdouble skin_scale)
{
	return skin_scale;
}

void util_set_default_window_size(GtkWindow *w, gint dw, gint dh)
{
	(void) w;
	(void) dw;
	(void) dh;
}

void dock_resize_widget(GtkWidget *w, gint width, gint height)
{
	(void) w;
	(void) width;
	(void) height;
}

void widget_surface_root_origin(GtkWidget *w, gint *x, gint *y)
{
	(void) w;
	if (x)
		*x = 0;
	if (y)
		*y = 0;
}

void local_action_play(void) {}
void local_action_pause(void) {}
void local_action_stop(void) {}
void local_action_eject(void) {}
void local_action_playlist_prev(void) {}
void local_action_playlist_next(void) {}
void local_action_toggle_repeat(void) {}
void local_action_toggle_shuffle(void) {}

GdkRGBA *get_skin_color(SkinColorIndex si)
{
	static GdkRGBA c = { 0, 0, 0, 1 };
	(void) si;
	return &c;
}

int skin_get_id(void)
{
	return 1;
}

void skin_draw_pixmap(cairo_t *cr, SkinIndex si, gint xs, gint ys,
		      gint xd, gint yd, gint w, gint h)
{
	(void) cr;
	(void) si;
	(void) xs;
	(void) ys;
	(void) xd;
	(void) yd;
	(void) w;
	(void) h;
}

void window_placement_cancel_pending(void)
{
}
