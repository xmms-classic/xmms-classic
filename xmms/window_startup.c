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

#include "xmms.h"
#include "cvr_default.h"
#include "window_geometry.h"
#include "window_startup.h"
#include <math.h>
#include <string.h>

#define WINDOW_SKIN_MAIN_W 275
#define WINDOW_SKIN_MAIN_H 116
#define WINDOW_SKIN_EQ_W 275
#define WINDOW_SKIN_EQ_H 116
#define WINDOW_DEFAULT_PLAYLIST_W 550
#define WINDOW_DEFAULT_PLAYLIST_H 232
#define WINDOW_DEFAULT_COVER_W 275
#define WINDOW_DEFAULT_COVER_H 232

static WindowRect primary_workarea(void)
{
	GdkDisplay *display = gdk_display_get_default();
	GdkRectangle area = { 0, 0, 1280, 1024 };

	if (display)
	{
		GdkMonitor *monitor = g_list_model_get_item(
			gdk_display_get_monitors(display), 0);

		if (monitor)
		{
			GdkRectangle geometry = { 0, 0, 0, 0 };

			gdk_monitor_get_geometry(monitor, &geometry);
			if (GDK_IS_X11_MONITOR(monitor))
				gdk_x11_monitor_get_workarea(monitor, &area);
			else
				area = geometry;
			if (area.width <= 0 || area.height <= 0)
				area = geometry;
			g_object_unref(monitor);
		}
	}
	if (area.width <= 0 || area.height <= 0)
		area = (GdkRectangle) { 0, 0, 1280, 1024 };
	return (WindowRect) { area.x, area.y, area.width, area.height };
}

static gboolean state_valid(WindowGeometryState state)
{
	return state == WINDOW_GEOMETRY_VALID;
}

static WindowRect core_rect(gint index, const Config *c, gint scale,
			    gboolean old)
{
	gint ref_scale = old ? (c->window_scale > 0 ? c->window_scale : 1) :
		scale;
	WindowRect rect = { 0, 0, 0, 0 };

	if (index == 0)
	{
		rect.x = c->player_x;
		rect.y = c->player_y;
		rect.width = WINDOW_SKIN_MAIN_W * ref_scale;
		rect.height = WINDOW_SKIN_MAIN_H * ref_scale;
	}
	else if (index == 1)
	{
		gint eq_scale = c->eq_doublesize_linked ? ref_scale : 1;

		rect.x = c->equalizer_x;
		rect.y = c->equalizer_y;
		rect.width = WINDOW_SKIN_EQ_W * eq_scale;
		rect.height = WINDOW_SKIN_EQ_H * eq_scale;
	}
	else
	{
		rect.x = c->playlist_x;
		rect.y = c->playlist_y;
		rect.width = c->playlist_width * ref_scale;
		rect.height = c->playlist_height * ref_scale;
	}
	return rect;
}

static WindowRect core_rect_new(gint index, gint x, gint y, const Config *c,
				gint scale)
{
	WindowRect rect = core_rect(index, c, scale, FALSE);

	rect.x = x;
	rect.y = y;
	return rect;
}

static void apply_default_layout(Config *c, gint scale, const WindowRect *wa,
				 gboolean cover_layout)
{
	GdkRectangle area = { wa->x, wa->y, wa->width, wa->height };
	CvrDefaultLayout layout;

	cvr_default_fresh_layout(scale, cover_layout ?
				 WINDOW_DEFAULT_PLAYLIST_H : c->playlist_height,
				 &area, &layout);
	c->player_x = layout.main_rect.x;
	c->player_y = layout.main_rect.y;
	c->equalizer_x = layout.equalizer_rect.x;
	c->equalizer_y = layout.equalizer_rect.y;
	c->playlist_x = layout.playlist_rect.x;
	c->playlist_y = layout.playlist_rect.y;
	if (cover_layout)
	{
		c->playlist_width = WINDOW_DEFAULT_PLAYLIST_W;
		c->playlist_height = WINDOW_DEFAULT_PLAYLIST_H;
		c->layout_playlist_width = WINDOW_DEFAULT_PLAYLIST_W;
		c->layout_playlist_height = WINDOW_DEFAULT_PLAYLIST_H;
		c->cover_position_override = TRUE;
		c->cover_size_override = TRUE;
		c->cover_override_x = layout.cvr_rect.x;
		c->cover_override_y = layout.cvr_rect.y;
		c->cover_override_width = WINDOW_DEFAULT_COVER_W;
		c->cover_override_height = WINDOW_DEFAULT_COVER_H;
	}
}

static gboolean core_present(gint index, const Config *c)
{
	if (index == 0)
		return state_valid(c->player_geometry_state);
	if (index == 1)
		return state_valid(c->equalizer_geometry_state);
	return state_valid(c->playlist_geometry_state);
}

static void resnap_saved_core(Config *c, gint scale)
{
	gint old_scale = c->window_scale > 0 ? c->window_scale : 1;
	WindowRect old_rects[3];
	gboolean present[3];
	gint i;

	if (old_scale == scale)
		return;
	for (i = 0; i < 3; i++)
	{
		present[i] = core_present(i, c);
		old_rects[i] = core_rect(i, c, scale, TRUE);
	}
	window_geometry_scale_groups(old_rects, present, 3,
				     (gdouble) scale / old_scale);
	for (i = 0; i < 3; i++)
	{
		if (!present[i])
			continue;
		if (i == 0)
		{
			c->player_x = old_rects[i].x;
			c->player_y = old_rects[i].y;
		}
		else if (i == 1)
		{
			c->equalizer_x = old_rects[i].x;
			c->equalizer_y = old_rects[i].y;
		}
		else
		{
			c->playlist_x = old_rects[i].x;
			c->playlist_y = old_rects[i].y;
		}
	}
}

static void place_missing_core(Config *c, gint scale, const WindowRect *wa)
{
	WindowRect obstacles[4];
	gint n = 0, i;

	for (i = 0; i < 3; i++)
	{
		if (!core_present(i, c))
			continue;
		if (i == 0)
			obstacles[n++] = core_rect_new(i, c->player_x,
						       c->player_y, c, scale);
		else if (i == 1)
			obstacles[n++] = core_rect_new(i, c->equalizer_x,
						       c->equalizer_y, c,
						       scale);
		else
			obstacles[n++] = core_rect_new(i, c->playlist_x,
						       c->playlist_y, c,
						       scale);
	}
	if (c->cover_position_override || state_valid(c->cover_geometry_state))
	{
		gint cx = c->cover_position_override ?
			c->cover_override_x : c->cover_x;
		gint cy = c->cover_position_override ?
			c->cover_override_y : c->cover_y;
		gint cw = c->cover_position_override ?
			c->cover_override_width : c->cover_width;
		gint ch = c->cover_position_override ?
			c->cover_override_height : c->cover_height;

		obstacles[n++] = (WindowRect) { cx, cy, cw * scale,
					       ch * scale };
	}
	if (n == 0)
	{
		apply_default_layout(c, scale, wa, FALSE);
		return;
	}
	for (i = 0; i < 3; i++)
	{
		WindowRect rect;
		gint w, h;
		WindowPlacementRole role = (WindowPlacementRole) i;

		if (core_present(i, c))
			continue;
		if (i == 0)
		{
			w = WINDOW_SKIN_MAIN_W * scale;
			h = WINDOW_SKIN_MAIN_H * scale;
		}
		else if (i == 1)
		{
			gint eq_scale = c->eq_doublesize_linked ? scale : 1;

			w = WINDOW_SKIN_EQ_W * eq_scale;
			h = WINDOW_SKIN_EQ_H * eq_scale;
		}
		else
		{
			w = c->playlist_width * scale;
			h = c->playlist_height * scale;
		}
		rect = window_geometry_safe_placement(obstacles, n, w, h, wa,
						      role);
		if (i == 0)
		{
			c->player_x = rect.x;
			c->player_y = rect.y;
			c->player_geometry_state = WINDOW_GEOMETRY_VALID;
		}
		else if (i == 1)
		{
			c->equalizer_x = rect.x;
			c->equalizer_y = rect.y;
			c->equalizer_geometry_state = WINDOW_GEOMETRY_VALID;
		}
		else
		{
			c->playlist_x = rect.x;
			c->playlist_y = rect.y;
			c->playlist_geometry_state = WINDOW_GEOMETRY_VALID;
		}
		obstacles[n++] = rect;
	}
}

void window_startup_prepare(gint scale)
{
	WindowRect wa = primary_workarea();

	scale = MAX(scale, 1);
	if (!cfg.save_window_position)
	{
		apply_default_layout(&cfg, scale, &wa, TRUE);
		cfg.player_geometry_state = WINDOW_GEOMETRY_VALID;
		cfg.equalizer_geometry_state = WINDOW_GEOMETRY_VALID;
		cfg.playlist_geometry_state = WINDOW_GEOMETRY_VALID;
		return;
	}
	resnap_saved_core(&cfg, scale);
	place_missing_core(&cfg, scale, &wa);
}
