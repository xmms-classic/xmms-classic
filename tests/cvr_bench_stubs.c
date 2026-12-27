/* Plain link stubs for the CoverViewerXP resize benchmark executable.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <gtk/gtk.h>
#include "libxmms/xmmsctrl.h"
#include "xmms/widget.h"
#include "xmms/skinnedwin.h"
#include "xmms/skin.h"
#include "xmms/util_scale.h"
#include "xmms/vis.h"
#include "xmms/main.h"

Config cfg = { .save_window_position = TRUE };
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

void widget_surface_root_origin(GtkWidget *w, gint *x, gint *y)
{
	(void) w;
	if (x)
		*x = 0;
	if (y)
		*y = 0;
}

void xmms_remote_play(gint s)
{
	(void) s;
}

void xmms_remote_pause(gint s)
{
	(void) s;
}

void xmms_remote_stop(gint s)
{
	(void) s;
}

void xmms_remote_main_win_toggle(gint s, gboolean show)
{
	(void) s;
	(void) show;
}

void xmms_remote_eject(gint s)
{
	(void) s;
}

void xmms_remote_playlist_prev(gint s)
{
	(void) s;
}

void xmms_remote_playlist_next(gint s)
{
	(void) s;
}

void xmms_remote_toggle_repeat(gint s)
{
	(void) s;
}

void xmms_remote_toggle_shuffle(gint s)
{
	(void) s;
}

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

gboolean xmms_remote_is_playing(gint s)
{
	(void) s;
	return FALSE;
}

gint xmms_remote_get_playlist_length(gint s)
{
	(void) s;
	return 0;
}

gint xmms_remote_get_playlist_pos(gint s)
{
	(void) s;
	return 0;
}

gchar *xmms_remote_get_playlist_file(gint s, gint pos)
{
	(void) s;
	(void) pos;
	return NULL;
}

gchar *xmms_remote_get_playlist_title(gint s, gint pos)
{
	(void) s;
	(void) pos;
	return NULL;
}

gint xmms_remote_get_output_time(gint s)
{
	(void) s;
	return 0;
}

gboolean xmms_remote_is_repeat(gint s)
{
	(void) s;
	return FALSE;
}

gboolean xmms_remote_is_shuffle(gint s)
{
	(void) s;
	return FALSE;
}

void xmms_remote_play_pause(gint s)
{
	(void) s;
}
