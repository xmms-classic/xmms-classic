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
#include "window_positions.h"
#include "window_geometry.h"
#include "window_startup.h"
#include "util_scale.h"
#include "playlistwin.h"
#include "skinnedwin_align.h"
#include <math.h>
#include <string.h>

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

static void sw_store_core_rect(WindowRecoveryRole role,
			       const WindowRect * rect)
{
	WindowPositionMeta *meta = &cfg.position_meta[role];

	if (meta->recovery_present)
	{
		if (cfg.save_window_position)
			window_positions_record_recovery(&cfg, role,
							 rect->x, rect->y);
		else
		{
			meta->recovery_x = rect->x;
			meta->recovery_y = rect->y;
			window_positions_set_display(&cfg, role, rect->x,
						     rect->y);
		}
		return;
	}
	if (role == WINDOW_RECOVERY_ROLE_EQUALIZER)
	{
		cfg.equalizer_x = rect->x;
		cfg.equalizer_y = rect->y;
	}
	else if (role == WINDOW_RECOVERY_ROLE_PLAYLIST)
	{
		cfg.playlist_x = rect->x;
		cfg.playlist_y = rect->y;
	}
	else
	{
		cfg.player_x = rect->x;
		cfg.player_y = rect->y;
	}
	window_positions_set_display(&cfg, role, rect->x, rect->y);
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
		sw_store_core_rect(WINDOW_RECOVERY_ROLE_PLAYER, &rects[0]);
	}
	if (present[1])
	{
		dock_set_uposition(skinnedwin_window(eq_sw), rects[1].x,
				   rects[1].y);
		sw_store_core_rect(WINDOW_RECOVERY_ROLE_EQUALIZER, &rects[1]);
	}
	if (present[2])
	{
		dock_set_uposition(skinnedwin_window(pl_sw), rects[2].x,
				   rects[2].y);
		sw_store_core_rect(WINDOW_RECOVERY_ROLE_PLAYLIST, &rects[2]);
	}
	if (present[3] && cover_skin_w > 0 && cover_skin_h > 0 &&
	    cvr_layout_resolve_plugin(&cvr) && cvr.apply_geometry)
	{
		gboolean recovered =
			cfg.position_meta[WINDOW_RECOVERY_ROLE_COVER].
			recovery_present;

		if (!recovered)
		{
			cfg.cover_x = rects[3].x;
			cfg.cover_y = rects[3].y;
			if (cfg.save_window_position)
				window_positions_remember_intended(&cfg, WINDOW_RECOVERY_ROLE_COVER);
		}
		else
		{
			cfg.cover_apply_recovery = FALSE;
			cvr.apply_geometry(cfg.cover_x, cfg.cover_y,
					   cover_skin_w, cover_skin_h);
		}
		cfg.cover_width = cover_skin_w;
		cfg.cover_height = cover_skin_h;
		window_positions_set_display(&cfg,
					     WINDOW_RECOVERY_ROLE_COVER,
					     rects[3].x, rects[3].y);
		cfg.cover_apply_recovery = recovered;
		cvr.apply_geometry(rects[3].x, rects[3].y, cover_skin_w,
				   cover_skin_h);
		cfg.cover_apply_recovery = FALSE;
	}
}

static void sw_scale_recovered_intent(gint old_scale, gint new_scale,
				      const WindowRect *displayed,
				      const gboolean *present,
				      const WindowLayoutSize *sizes,
				      gint cover_skin_w, gint cover_skin_h)
{
	WindowRect intended[4] = { { 0 } };
	gint old_x[4] = { 0 }, old_y[4] = { 0 };
	gboolean all_present[4];
	gboolean recovered[4];
	gint old_eq = cfg.eq_doublesize_linked ? old_scale : 1;
	gint i;

	(void) displayed;
	for (i = 0; i < 4; i++)
	{
		all_present[i] = present[i];
		recovered[i] = present[i] &&
			cfg.position_meta[i].recovery_present;
		if (!present[i])
			continue;
		if (i == 0)
			old_x[i] = cfg.player_x, old_y[i] = cfg.player_y;
		else if (i == 1)
			old_x[i] = cfg.equalizer_x, old_y[i] = cfg.equalizer_y;
		else if (i == 2)
			old_x[i] = cfg.playlist_x, old_y[i] = cfg.playlist_y;
		else
			old_x[i] = cfg.cover_x, old_y[i] = cfg.cover_y;
		if (i == 0)
			intended[i] = (WindowRect) {
				cfg.player_x, cfg.player_y, 275 * old_scale,
				(cfg.player_shaded ? 14 : 116) * old_scale
			};
		else if (i == 1)
			intended[i] = (WindowRect) {
				cfg.equalizer_x, cfg.equalizer_y, 275 * old_eq,
				(cfg.equalizer_shaded ? 14 : 116) * old_eq
			};
		else if (i == 2)
			intended[i] = (WindowRect) {
				cfg.playlist_x, cfg.playlist_y,
				cfg.playlist_width * old_scale,
				(cfg.playlist_shaded ? 14 :
				 cfg.playlist_height) * old_scale
			};
		else
			intended[i] = (WindowRect) {
				cfg.cover_x, cfg.cover_y,
				cover_skin_w * old_scale,
				cover_skin_h * old_scale
			};
	}
	window_layout_scale_device(intended, sizes, util_device_scale(),
				   all_present, (gdouble)new_scale / old_scale);
	for (i = 0; i < 4; i++)
	{
		if (!recovered[i])
			continue;
		if (i == 0)
		{
			cfg.player_x = intended[i].x;
			cfg.player_y = intended[i].y;
		}
		else if (i == 1)
		{
			cfg.equalizer_x = intended[i].x;
			cfg.equalizer_y = intended[i].y;
		}
		else if (i == 2)
		{
			cfg.playlist_x = intended[i].x;
			cfg.playlist_y = intended[i].y;
		}
		else
		{
			cfg.cover_x = intended[i].x;
			cfg.cover_y = intended[i].y;
		}
		window_positions_remember_intended_scaled(
			&cfg, (WindowRecoveryRole) i,
			intended[i].x - old_x[i], intended[i].y - old_y[i]);
	}
}

static void sw_capture_baseline_snapshot(SkinnedWindow *main_sw,
					 SkinnedWindow *eq_sw,
					 SkinnedWindow *pl_sw)
{
	CvrLayoutPlugin cvr;
	gint cw = 0, ch = 0;

	sw_core_old_rect(main_sw, &cfg.enlarge_saved_rect[0]);
	sw_core_old_rect(eq_sw, &cfg.enlarge_saved_rect[1]);
	sw_core_old_rect(pl_sw, &cfg.enlarge_saved_rect[2]);
	cfg.enlarge_saved_pl_w = cfg.playlist_width;
	cfg.enlarge_saved_pl_h = cfg.playlist_height;
	if (cvr_layout_resolve_plugin(&cvr) &&
	    sw_cover_old_rect(&cvr, MAX(cfg.doublesize + 1, 1),
			      &cfg.enlarge_saved_rect[3], &cw, &ch))
	{
		cfg.enlarge_saved_cover_w = cw;
		cfg.enlarge_saved_cover_h = ch;
		return;
	}
	cfg.enlarge_saved_rect[3] = (WindowRect) {
		cfg.cover_x, cfg.cover_y,
		MAX(cfg.cover_width, 1) * MAX(cfg.doublesize + 1, 1),
		MAX(cfg.cover_height, 1) * MAX(cfg.doublesize + 1, 1)
	};
	cfg.enlarge_saved_cover_w = MAX(cfg.cover_width, 1);
	cfg.enlarge_saved_cover_h = MAX(cfg.cover_height, 1);
}

static void sw_enter_enlarged_view(gint new_scale, SkinnedWindow *main_sw,
				  SkinnedWindow *eq_sw, SkinnedWindow *pl_sw)
{
	CvrLayoutPlugin cvr;
	WindowRect slots[4], wa = window_startup_workarea(NULL);
	gboolean visible[4];
	gboolean have_cvr = cvr_layout_resolve_plugin(&cvr) &&
		cvr.get_window && cvr.get_window();
	gint i;

	sw_capture_baseline_snapshot(main_sw, eq_sw, pl_sw);
	cfg.enlarge_view_active = TRUE;
	window_layout_forget_scale(new_scale);
	cfg.doublesize = new_scale - 1;
	playlistwin_apply_size(550, 232);
	skinnedwin_resize_scale(main_sw, cfg.doublesize);
	if (cfg.eq_doublesize_linked)
		skinnedwin_apply_scale(eq_sw);
	skinnedwin_apply_scale(pl_sw);

	visible[0] = gtk_widget_get_visible(skinnedwin_window(main_sw));
	visible[1] = gtk_widget_get_visible(skinnedwin_window(eq_sw));
	visible[2] = gtk_widget_get_visible(skinnedwin_window(pl_sw));
	visible[3] = have_cvr && gtk_widget_get_visible(cvr.get_window());
	window_layout_default_slots(new_scale, &wa, visible, slots);
	for (i = 0; i < 3; i++)
	{
		SkinnedWindow *sw = i == 0 ? main_sw : (i == 1 ? eq_sw : pl_sw);

		dock_set_uposition(skinnedwin_window(sw), slots[i].x, slots[i].y);
		window_positions_set_display(&cfg, (WindowRecoveryRole) i,
					     slots[i].x, slots[i].y);
	}
	if (have_cvr && cvr.apply_geometry)
		cvr.apply_geometry(slots[3].x, slots[3].y, 275, 232);
	skinnedwin_align_start(slots, TRUE, TRUE);
}

void skinnedwin_layout_place_shown(SkinnedWindow * sw)
{
	SkinnedRole role = sw->spec->role;
	SkinnedWindow *main_sw = skinnedwin_by_role(SKINNED_ROLE_PLAYER);
	WindowRect pos;
	gint mx, my, s = MAX(cfg.doublesize + 1, 1), idx;

	if (!cfg.enlarge_view_active || !main_sw ||
	    !gtk_widget_get_visible(skinnedwin_window(sw)))
		return;
	dock_get_widget_pos(skinnedwin_window(main_sw), &mx, &my);
	if (role == SKINNED_ROLE_EQUALIZER)
	{
		pos = (WindowRect) { mx, my + 116 * s, 0, 0 };
		idx = 1;
	}
	else if (role == SKINNED_ROLE_PLAYLIST)
	{
		pos = (WindowRect) { mx, my + 232 * s, 0, 0 };
		idx = 2;
	}
	else
		return;
	dock_set_uposition(skinnedwin_window(sw), pos.x, pos.y);
	window_positions_set_display(&cfg, (WindowRecoveryRole) idx, pos.x, pos.y);
}

void skinnedwin_set_scale_all(gint new_scale)
{
	SkinnedWindow *main_sw = skinnedwin_by_role(SKINNED_ROLE_PLAYER);
	SkinnedWindow *eq_sw = skinnedwin_by_role(SKINNED_ROLE_EQUALIZER);
	SkinnedWindow *pl_sw = skinnedwin_by_role(SKINNED_ROLE_PLAYLIST);
	WindowRect rects[4], out[4], workareas[4];
	gboolean present[4], out_present[4];
	WindowLayoutSize sizes[4];
	gint old_scale, eq_scale;
	gint cover_skin_w = 0, cover_skin_h = 0;
	gint i;

	if (!main_sw || !eq_sw || !pl_sw)
		return;
	old_scale = MAX(cfg.doublesize + 1, 1);
	new_scale = CLAMP(new_scale, 1, XMMS_SKIN_MAX_SCALE);
	if (new_scale == old_scale)
		return;
	if (new_scale > old_scale)
	{
		sw_enter_enlarged_view(new_scale, main_sw, eq_sw, pl_sw);
		return;
	}
	if (cfg.enlarge_view_active)
	{
		WindowRect saved[4];
		gboolean all_present[4] = { TRUE, TRUE, TRUE, TRUE };
		gint pl_w = cfg.enlarge_saved_pl_w;
		gint pl_h = cfg.enlarge_saved_pl_h;
		gint cw = cfg.enlarge_saved_cover_w;
		gint ch = cfg.enlarge_saved_cover_h;

		memcpy(saved, cfg.enlarge_saved_rect, sizeof (saved));
		cfg.enlarge_view_active = FALSE;
		window_layout_forget_scale(old_scale);
		playlistwin_apply_size(pl_w, pl_h);
		sw_apply_layout(new_scale, saved, all_present, cw, ch);
		skinnedwin_align_start(saved, FALSE, FALSE);
		return;
	}
	sw_capture_layout(old_scale, rects, present, &cover_skin_w,
			  &cover_skin_h, FALSE);
	eq_scale = cfg.eq_doublesize_linked ? new_scale : 1;
	sizes[0] = (WindowLayoutSize){skinnedwin_skin_width(main_sw) * new_scale,
				      skinnedwin_skin_height(main_sw) * new_scale};
	sizes[1] = (WindowLayoutSize){skinnedwin_skin_width(eq_sw) * eq_scale,
				      skinnedwin_skin_height(eq_sw) * eq_scale};
	sizes[2] = (WindowLayoutSize){skinnedwin_skin_width(pl_sw) * new_scale,
				      skinnedwin_skin_height(pl_sw) * new_scale};
	sizes[3] = (WindowLayoutSize){cover_skin_w * new_scale, cover_skin_h * new_scale};
	for (i = 0; i < 4; i++)
		workareas[i] = window_startup_workarea(
			present[i] ? &rects[i] :
			(present[0] ? &rects[0] : NULL));
	window_layout_scale_device(rects, sizes, util_device_scale(),
				   present, (gdouble)new_scale / old_scale);
	memcpy(out, rects, sizeof (out));
	memcpy(out_present, present, sizeof (out_present));
	window_layout_fit_workareas(out, out_present, 4, rects, workareas);
	sw_scale_recovered_intent(old_scale, new_scale, out, present,
				  sizes, cover_skin_w, cover_skin_h);
	sw_apply_layout(new_scale, out, out_present, cover_skin_w,
			cover_skin_h);
	skinnedwin_align_start(out, FALSE, cfg.enlarge_view_active);
}

void skinnedwin_layout_sync(void)
{
	WindowRect rects[4];
	gboolean present[4], recovered[4];
	gint scale, cover_skin_w = 0, cover_skin_h = 0;

	if (!mainwin || !skinnedwin_by_role(SKINNED_ROLE_PLAYER) ||
	    cfg.enlarge_view_active)
		return;
	scale = MAX(cfg.doublesize + 1, 1);
	if (!window_layout_state_valid(scale))
		return;
	sw_capture_layout(scale, rects, present, &cover_skin_w,
			  &cover_skin_h, TRUE);
	for (gint i = 0; i < 4; i++)
		recovered[i] = cfg.position_meta[i].recovery_present;
	window_layout_sync_roles(scale, rects, present, recovered);
}
