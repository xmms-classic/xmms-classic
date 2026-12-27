/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2000  Peter Alm, Mikael Alm, Olle Hallnas, Thomas Nilsson and 4Front Technologies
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
#include "skinnedwin_internal.h"
#include "cvr_layout_common.h"
#include "window_layout.h"
#include "window_startup.h"
#include <math.h>
#include <string.h>

typedef struct
{
	gint x, y, w, h;
} SWDockGeom;

static gboolean sw_dock_resnap_pair(GtkWidget * follower, gint * fx, gint * fy,
				    gint fw, gint fh,
				    const SWDockGeom * leader_old,
				    const SWDockGeom * leader_new)
{
	gint nx = *fx, ny = *fy;

	if (abs(*fx - leader_old->x) <= cfg.snap_distance)
	{
		if (abs(*fy - (leader_old->y + leader_old->h)) <= cfg.snap_distance)
			ny = leader_new->y + leader_new->h;
		else if (abs((*fy + fh) - leader_old->y) <= cfg.snap_distance)
			ny = leader_new->y - fh;
	}
	if (abs(*fy - leader_old->y) <= cfg.snap_distance)
	{
		if (abs(*fx - (leader_old->x + leader_old->w)) <= cfg.snap_distance)
			nx = leader_new->x + leader_new->w;
		else if (abs((*fx + fw) - leader_old->x) <= cfg.snap_distance)
			nx = leader_new->x - fw;
	}
	if (nx == *fx && ny == *fy)
		return FALSE;
	*fx = nx;
	*fy = ny;
	dock_set_uposition(follower, nx, ny);
	return TRUE;
}

static void sw_resnap_group(SkinnedWindow * main_sw, SkinnedWindow * eq_sw,
			    SkinnedWindow * pl_sw,
			    const SWDockGeom * main_old,
			    const SWDockGeom * eq_old,
			    const SWDockGeom * pl_old, gboolean eq_resized)
{
	SWDockGeom main_new, eq_new, pl_new;

	main_new = *main_old;
	main_new.w = skinnedwin_device_w(main_sw);
	main_new.h = skinnedwin_device_h(main_sw);

	eq_new = *eq_old;
	if (eq_resized)
	{
		eq_new.w = skinnedwin_device_w(eq_sw);
		eq_new.h = skinnedwin_device_h(eq_sw);
	}

	pl_new = *pl_old;
	pl_new.w = skinnedwin_device_w(pl_sw);
	pl_new.h = skinnedwin_device_h(pl_sw);

	if (eq_resized)
		sw_dock_resnap_pair(skinnedwin_window(eq_sw), &eq_new.x, &eq_new.y,
				    eq_new.w, eq_new.h, main_old, &main_new);
	if (eq_resized &&
	    sw_dock_resnap_pair(skinnedwin_window(pl_sw), &pl_new.x, &pl_new.y,
				pl_new.w, pl_new.h, eq_old, &eq_new))
		return;
	sw_dock_resnap_pair(skinnedwin_window(pl_sw), &pl_new.x, &pl_new.y,
			    pl_new.w, pl_new.h, main_old, &main_new);
}

static void sw_config_size(SkinnedWindow * sw, gint scale, SWDockGeom * geom)
{
	geom->w = skinnedwin_skin_width(sw) * scale;
	geom->h = skinnedwin_skin_height(sw) * scale;
}

static void sw_core_old_rect(SkinnedWindow * sw, WindowRect * rect)
{
	dock_get_widget_pos(skinnedwin_window(sw), &rect->x, &rect->y);
	rect->width = skinnedwin_device_w(sw);
	rect->height = skinnedwin_device_h(sw);
}

static gboolean sw_cover_old_rect(const CvrLayoutPlugin * cvr, gint old_scale,
				  WindowRect * rect, gint * skin_w, gint * skin_h)
{
	gint x = 0, y = 0, w = 0, h = 0;

	if (cvr->get_geometry)
	{
		if (!cvr->get_geometry(&x, &y, &w, &h))
			return FALSE;
	}
	else if (cvr->get_window)
	{
		GtkWidget *window = cvr->get_window();

		if (!window)
			return FALSE;
		dock_get_widget_pos(window, &x, &y);
		dock_get_widget_size(window, &w, &h);
		w = MAX(1, (gint) rint((gdouble) w / old_scale));
		h = MAX(1, (gint) rint((gdouble) h / old_scale));
	}
	else
		return FALSE;
	if (w <= 0 || h <= 0)
		return FALSE;
	*skin_w = w;
	*skin_h = h;
	rect->x = x;
	rect->y = y;
	rect->width = w * old_scale;
	rect->height = h * old_scale;
	return TRUE;
}

static void sw_capture_layout(gint scale, WindowRect * rects,
			      gboolean * present, gint * cover_skin_w,
			      gint * cover_skin_h, gboolean saving)
{
	SkinnedWindow *main_sw = skinnedwin_by_role(SKINNED_ROLE_PLAYER);
	SkinnedWindow *eq_sw = skinnedwin_by_role(SKINNED_ROLE_EQUALIZER);
	SkinnedWindow *pl_sw = skinnedwin_by_role(SKINNED_ROLE_PLAYLIST);
	CvrLayoutPlugin cvr;
	gboolean cover_present = FALSE;

	memset(rects, 0, sizeof (WindowRect) * WINDOW_LAYOUT_ROLE_COUNT);
	memset(present, 0, sizeof (gboolean) * WINDOW_LAYOUT_ROLE_COUNT);
	*cover_skin_w = 0;
	*cover_skin_h = 0;
	if (main_sw)
	{
		sw_core_old_rect(main_sw, &rects[0]);
		present[0] = TRUE;
	}
	if (eq_sw)
	{
		sw_core_old_rect(eq_sw, &rects[1]);
		present[1] = TRUE;
	}
	if (pl_sw)
	{
		sw_core_old_rect(pl_sw, &rects[2]);
		present[2] = TRUE;
	}
	if (!cvr_layout_resolve_plugin(&cvr))
		return;
	if (saving ? cvr_layout_plugin_enabled(cvr.plugin) :
	    cvr_layout_plugin_active(cvr.plugin))
		cover_present = sw_cover_old_rect(&cvr, scale, &rects[3],
						  cover_skin_w,
						  cover_skin_h);
	present[3] = cover_present;
}

static void sw_apply_layout(gint scale, const WindowRect * rects,
			    const gboolean * present, gint cover_skin_w,
			    gint cover_skin_h)
{
	SkinnedWindow *main_sw = skinnedwin_by_role(SKINNED_ROLE_PLAYER);
	SkinnedWindow *eq_sw = skinnedwin_by_role(SKINNED_ROLE_EQUALIZER);
	SkinnedWindow *pl_sw = skinnedwin_by_role(SKINNED_ROLE_PLAYLIST);
	CvrLayoutPlugin cvr;

	cfg.doublesize = scale - 1;
	skinnedwin_resize_scale(main_sw, cfg.doublesize);
	if (cfg.eq_doublesize_linked)
		skinnedwin_apply_scale(eq_sw);
	skinnedwin_apply_scale(pl_sw);
	if (present[0])
	{
		dock_set_uposition(skinnedwin_window(main_sw), rects[0].x,
				   rects[0].y);
		cfg.player_x = rects[0].x;
		cfg.player_y = rects[0].y;
	}
	if (present[1])
	{
		dock_set_uposition(skinnedwin_window(eq_sw), rects[1].x,
				   rects[1].y);
		cfg.equalizer_x = rects[1].x;
		cfg.equalizer_y = rects[1].y;
	}
	if (present[2])
	{
		dock_set_uposition(skinnedwin_window(pl_sw), rects[2].x,
				   rects[2].y);
		cfg.playlist_x = rects[2].x;
		cfg.playlist_y = rects[2].y;
	}
	if (present[3] && cover_skin_w > 0 && cover_skin_h > 0 &&
	    cvr_layout_resolve_plugin(&cvr) && cvr.apply_geometry)
	{
		cfg.cover_x = rects[3].x;
		cfg.cover_y = rects[3].y;
		cfg.cover_width = cover_skin_w;
		cfg.cover_height = cover_skin_h;
		cvr.apply_geometry(rects[3].x, rects[3].y, cover_skin_w,
				   cover_skin_h);
	}
}

void skinnedwin_set_scale_all(gint new_scale)
{
	SkinnedWindow *main_sw = skinnedwin_by_role(SKINNED_ROLE_PLAYER);
	SkinnedWindow *eq_sw = skinnedwin_by_role(SKINNED_ROLE_EQUALIZER);
	SkinnedWindow *pl_sw = skinnedwin_by_role(SKINNED_ROLE_PLAYLIST);
	WindowRect rects[4], out[4], workarea;
	gboolean present[4], out_present[4];
	gint new_w[4], new_h[4], old_scale, eq_scale;
	gint cover_skin_w = 0, cover_skin_h = 0;

	if (!main_sw || !eq_sw || !pl_sw)
		return;
	old_scale = MAX(cfg.doublesize + 1, 1);
	new_scale = CLAMP(new_scale, 1, XMMS_SKIN_MAX_SCALE);
	if (new_scale == old_scale)
		return;
	sw_capture_layout(old_scale, rects, present, &cover_skin_w,
			  &cover_skin_h, FALSE);
	eq_scale = cfg.eq_doublesize_linked ? new_scale : 1;
	new_w[0] = skinnedwin_skin_width(main_sw) * new_scale;
	new_h[0] = skinnedwin_skin_height(main_sw) * new_scale;
	new_w[1] = skinnedwin_skin_width(eq_sw) * eq_scale;
	new_h[1] = skinnedwin_skin_height(eq_sw) * eq_scale;
	new_w[2] = skinnedwin_skin_width(pl_sw) * new_scale;
	new_h[2] = skinnedwin_skin_height(pl_sw) * new_scale;
	new_w[3] = cover_skin_w * new_scale;
	new_h[3] = cover_skin_h * new_scale;
	workarea = window_startup_workarea(present[0] ? &rects[0] : NULL);
	window_layout_plan_scale(old_scale, new_scale, rects, present,
				 new_w, new_h, &workarea, out, out_present);
	sw_apply_layout(new_scale, out, out_present, cover_skin_w,
			cover_skin_h);
}

void skinnedwin_layout_sync(void)
{
	WindowRect rects[4];
	gboolean present[4];
	gint scale, cover_skin_w = 0, cover_skin_h = 0;

	if (!mainwin || !skinnedwin_by_role(SKINNED_ROLE_PLAYER))
		return;
	scale = MAX(cfg.doublesize + 1, 1);
	if (!window_layout_state_valid(scale))
		return;
	sw_capture_layout(scale, rects, present, &cover_skin_w,
			  &cover_skin_h, TRUE);
	window_layout_sync(scale, rects, present);
}

void skinnedwin_resnap_startup(gboolean positions_scaled)
{
	SkinnedWindow *main_sw = skinnedwin_by_role(SKINNED_ROLE_PLAYER);
	SkinnedWindow *eq_sw = skinnedwin_by_role(SKINNED_ROLE_EQUALIZER);
	SkinnedWindow *pl_sw = skinnedwin_by_role(SKINNED_ROLE_PLAYLIST);
	SWDockGeom main_old, eq_old, pl_old;

	if (!main_sw || !eq_sw || !pl_sw)
		return;

	main_old.x = cfg.player_x;
	main_old.y = cfg.player_y;
	eq_old.x = cfg.equalizer_x;
	eq_old.y = cfg.equalizer_y;
	pl_old.x = cfg.playlist_x;
	pl_old.y = cfg.playlist_y;
	if (positions_scaled && !cfg.show_wm_decorations)
	{
		dock_get_widget_size(skinnedwin_window(main_sw),
				     &main_old.w, &main_old.h);
		dock_get_widget_size(skinnedwin_window(eq_sw),
				     &eq_old.w, &eq_old.h);
		dock_get_widget_size(skinnedwin_window(pl_sw),
				     &pl_old.w, &pl_old.h);
	}
	else
	{
		sw_config_size(main_sw, 1, &main_old);
		sw_config_size(eq_sw, 1, &eq_old);
		sw_config_size(pl_sw, 1, &pl_old);
	}

	sw_resnap_group(main_sw, eq_sw, pl_sw, &main_old, &eq_old, &pl_old,
			cfg.eq_doublesize_linked);
}
