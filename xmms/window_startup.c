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
#include "util_scale.h"
#include "window_geometry.h"
#include "window_layout.h"
#include "window_positions.h"
#include "window_recovery.h"
#include "window_recovery_monitor.h"
#include "window_startup.h"
#include "window_startup_layout.h"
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

WindowRect window_startup_workarea(const WindowRect *anchor)
{
	GdkDisplay *display = gdk_display_get_default();
	GdkRectangle best = {0, 0, 1280, 1024};
	gint64 best_score = -1;

	if (display)
	{
		GListModel *monitors = gdk_display_get_monitors(display);
		GdkMonitor *primary = !anchor && GDK_IS_X11_DISPLAY(display) ? gdk_x11_display_get_primary_monitor(display) : NULL;
		guint n = monitors ? g_list_model_get_n_items(monitors) : 0;
		guint i;

		for (i = 0; i < n; i++)
		{
			GdkMonitor *monitor = g_list_model_get_item(monitors, i);
			GdkRectangle workarea;
			gint64 score = monitor == primary;

			if (!monitor)
				continue;
			workarea = util_monitor_device_workarea(monitor, NULL);
			g_object_unref(monitor);
			if (workarea.width <= 0 || workarea.height <= 0)
				continue;
			if (anchor)
			{
				gint left = MAX(anchor->x, workarea.x);
				gint top = MAX(anchor->y, workarea.y);
				gint right = MIN(anchor->x + anchor->width,
						 workarea.x + workarea.width);
				gint bottom = MIN(anchor->y + anchor->height,
						  workarea.y + workarea.height);

				if (right > left && bottom > top)
					score = (gint64) (right - left) *
						(bottom - top);
			}
			if (score > best_score)
			{
				best_score = score;
				best = workarea;
			}
		}
	}
	return (WindowRect){best.x, best.y, best.width, best.height};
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
	WindowRect rects[4] = { { 0 } };
	WindowLayoutSize sizes[4];
	gboolean present[4];
	gint old_eq = c->eq_doublesize_linked ? old_scale : 1;
	gint new_eq = c->eq_doublesize_linked ? scale : 1;
	gint cover_w = c->cover_position_override ?
		c->cover_override_width : c->cover_width;
	gint cover_h = c->cover_position_override ?
		c->cover_override_height : c->cover_height;
	gint i;

	if (c->window_scale <= 0 || old_scale == scale)
		return;
	present[0] = core_present(0, c);
	present[1] = core_present(1, c);
	present[2] = core_present(2, c);
	present[3] = c->cover_position_override ||
		state_valid(c->cover_geometry_state);
	rects[0] = (WindowRect) {
		c->player_x, c->player_y, WINDOW_SKIN_MAIN_W * old_scale,
		(c->player_shaded ? 14 : WINDOW_SKIN_MAIN_H) * old_scale
	};
	rects[1] = (WindowRect) {
		c->equalizer_x, c->equalizer_y, WINDOW_SKIN_EQ_W * old_eq,
		(c->equalizer_shaded ? 14 : WINDOW_SKIN_EQ_H) * old_eq
	};
	rects[2] = (WindowRect) {
		c->playlist_x, c->playlist_y, c->playlist_width * old_scale,
		(c->playlist_shaded ? 14 : c->playlist_height) * old_scale
	};
	rects[3] = (WindowRect) {
		c->cover_position_override ? c->cover_override_x : c->cover_x,
		c->cover_position_override ? c->cover_override_y : c->cover_y,
		cover_w * old_scale, cover_h * old_scale
	};
	sizes[0] = (WindowLayoutSize){WINDOW_SKIN_MAIN_W * scale,
				      (c->player_shaded ? 14 : WINDOW_SKIN_MAIN_H) * scale};
	sizes[1] = (WindowLayoutSize){WINDOW_SKIN_EQ_W * new_eq,
				      (c->equalizer_shaded ? 14 : WINDOW_SKIN_EQ_H) * new_eq};
	sizes[2] = (WindowLayoutSize){c->playlist_width * scale,
				      (c->playlist_shaded ? 14 : c->playlist_height) * scale};
	sizes[3] = (WindowLayoutSize){cover_w * scale, cover_h * scale};
	window_layout_scale_device(rects, sizes, util_device_scale(),
				   present, (gdouble)scale / old_scale);
	for (i = 0; i < 4; i++)
	{
		if (!present[i])
			continue;
		if (i == 0)
		{
			c->player_x = rects[i].x;
			c->player_y = rects[i].y;
		}
		else if (i == 1)
		{
			c->equalizer_x = rects[i].x;
			c->equalizer_y = rects[i].y;
		}
		else if (i == 2)
		{
			c->playlist_x = rects[i].x;
			c->playlist_y = rects[i].y;
		}
		else
		{
			c->cover_x = rects[i].x;
			c->cover_y = rects[i].y;
			if (c->cover_position_override)
			{
				c->cover_override_x = rects[i].x;
				c->cover_override_y = rects[i].y;
			}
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
		window_startup_apply_default_layout(c, scale, wa, FALSE);
		return;
	}
	for (i = 0; i < 3 && n < (gint)G_N_ELEMENTS(obstacles); i++) {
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

static void startup_recover(Config *c, gint scale)
{
	WindowRecoveryWindow windows[4];
	WindowRecoverySaved saved[4];
	WindowRecoveryInput input;
	WindowRecoveryResult results[4];
	GArray *workareas;
	gint count = 0, i, gscale = MAX(c->doublesize + 1, 1);
	gint eqscale = MAX(c->eq_doublesize_linked ? c->doublesize + 1 : 1, 1);
	WindowRect cover_rect = { 0 }, cover_drag = { 0 };
	gboolean cover_present = c->cover_position_override ||
		state_valid(c->cover_geometry_state);

	window_startup_repair_stack(c, scale);
	for (i = 0; i < 3; i++)
	{
		gint x, y, w, h, left, right;
		WindowRect r;

		if (!core_present(i, c))
			continue;
		if (i == 0)
		{
			x = c->player_x; y = c->player_y;
			w = WINDOW_SKIN_MAIN_W * gscale;
			h = (c->player_shaded ? 14 : WINDOW_SKIN_MAIN_H) *
				gscale;
			left = 15; right = 31;
		}
		else if (i == 1)
		{
			x = c->equalizer_x; y = c->equalizer_y;
			w = WINDOW_SKIN_EQ_W * eqscale;
			h = (c->equalizer_shaded ? 14 : WINDOW_SKIN_EQ_H) *
				eqscale;
			left = 0; right = 21;
		}
		else
		{
			x = c->playlist_x; y = c->playlist_y;
			w = c->playlist_width * gscale;
			h = (c->playlist_shaded ? 14 : c->playlist_height) *
				gscale;
			left = 0; right = 21;
		}
		r = (WindowRect) { x, y, w, h };
		windows[count].rect = r;
		windows[count].drag_region = (WindowRect) {
			x + left * (i == 1 ? eqscale : gscale), y,
			MAX(0, w - (left + right) * (i == 1 ? eqscale : gscale)),
			14 * (i == 1 ? eqscale : gscale)
		};
		windows[count].titlebar_height = 14 *
			(i == 1 ? eqscale : gscale);
		windows[count].scale = i == 1 ? eqscale : gscale;
		windows[count].role = (WindowRecoveryRole) i;
		windows[count].present = TRUE;
		saved[count].has_recovery = c->position_meta[i].recovery_present;
		saved[count].x = c->position_meta[i].recovery_x;
		saved[count].y = c->position_meta[i].recovery_y;
		count++;
	}
	if (cover_present)
	{
		window_startup_cover_rect(c, gscale, &cover_rect, &cover_drag);
		windows[count].rect = cover_rect;
		windows[count].drag_region = cover_drag;
		windows[count].titlebar_height = cover_drag.height;
		windows[count].scale = gscale;
		windows[count].role = WINDOW_RECOVERY_ROLE_COVER;
		windows[count].present = TRUE;
		saved[count].has_recovery = c->position_meta[3].recovery_present;
		saved[count].x = c->position_meta[3].recovery_x;
		saved[count].y = c->position_meta[3].recovery_y;
		count++;
	}
	if (count == 0)
		return;
	workareas = window_recovery_collect_workareas();
	input.workareas = (const WindowRect *) workareas->data;
	input.workarea_count = (gint) workareas->len;
	input.windows = windows;
	input.count = count;
	window_recovery_decide(&input, saved, results);
	for (i = 0; i < count; i++)
	{
		gint role = windows[i].role;

		if (!results[i].has_recovery)
		{
			window_positions_clear_recovery(c, role);
			window_positions_set_display(c, role,
						     results[i].rect.x,
						     results[i].rect.y);
			window_positions_remember_intended(c, role);
		}
		else
			window_positions_record_recovery(c, role,
							 results[i].recovery.x,
							 results[i].recovery.y);
		if (role == WINDOW_RECOVERY_ROLE_COVER &&
		    results[i].has_recovery)
		{
			c->cover_position_override = TRUE;
			c->cover_override_x = results[i].rect.x;
			c->cover_override_y = results[i].rect.y;
		}
	}
	g_array_free(workareas, TRUE);
	(void) cover_rect;
}
void window_startup_prepare(gint scale)
{
	WindowRect wa = window_startup_workarea(NULL);
	gboolean saved;

	scale = MAX(scale, 1);
	if (!cfg.save_window_position)
	{
		window_startup_apply_default_layout(&cfg, scale, &wa, TRUE);
		cfg.player_geometry_state = WINDOW_GEOMETRY_VALID;
		cfg.equalizer_geometry_state = WINDOW_GEOMETRY_VALID;
		cfg.playlist_geometry_state = WINDOW_GEOMETRY_VALID;
		cfg.cover_display_valid = TRUE;
		cfg.cover_display_x = cfg.cover_override_x;
		cfg.cover_display_y = cfg.cover_override_y;
		return;
	}
	saved = window_startup_apply_saved_layout(&cfg, scale);

	/* Validate monitor hints against the coordinates they were saved with. */
	window_positions_resolve_intended(&cfg);
	window_positions_resolve_recoveries(&cfg);
	if (cfg.cover_position_override) {
		cfg.cover_override_x = cfg.cover_x;
		cfg.cover_override_y = cfg.cover_y;
	}
	if (!saved)
		resnap_saved_core(&cfg, scale);
	place_missing_core(&cfg, scale, &wa);
	startup_recover(&cfg, scale);
}
