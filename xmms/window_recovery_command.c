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

#include "main_internal.h"
#include "cvr_layout_common.h"
#include "window_placement.h"
#include "window_positions.h"
#include "window_recovery.h"
#include "window_recovery_command.h"
#include "window_recovery_monitor.h"
#include <string.h>

typedef struct
{
	GtkWidget *widget;
	WindowRecoveryWindow win;
	gint role;
	gint width, height;
	gint fallback_w, fallback_h;
	gboolean has_drag;
}
RecoveryEntry;

static gboolean measure_widget(GtkWidget *widget, gint fallback_w,
			       gint fallback_h, WindowRect *rect)
{
	if (!widget)
		return FALSE;
	dock_get_widget_pos(widget, &rect->x, &rect->y);
	if (gtk_widget_get_mapped(widget))
		dock_get_widget_size(widget, &rect->width, &rect->height);
	else
	{
		rect->width = 0;
		rect->height = 0;
	}
	if (rect->width <= 0)
		rect->width = fallback_w;
	if (rect->height <= 0)
		rect->height = fallback_h;
	return rect->width > 0 && rect->height > 0;
}

static void intended_xy(WindowRecoveryRole role, gint *x, gint *y)
{
	if (role == WINDOW_RECOVERY_ROLE_EQUALIZER)
	{
		*x = cfg.equalizer_x;
		*y = cfg.equalizer_y;
	}
	else if (role == WINDOW_RECOVERY_ROLE_PLAYLIST)
	{
		*x = cfg.playlist_x;
		*y = cfg.playlist_y;
	}
	else if (role == WINDOW_RECOVERY_ROLE_COVER)
	{
		*x = cfg.cover_x;
		*y = cfg.cover_y;
	}
	else
	{
		*x = cfg.player_x;
		*y = cfg.player_y;
	}
}

static void add_core_entry(RecoveryEntry *entries, gint *count,
			   GtkWidget *widget, WindowRecoveryRole role,
			   gint scale, gint fallback_skin_w,
			   gint fallback_skin_h, gint drag_left,
			   gint drag_right)
{
	RecoveryEntry *entry = &entries[*count];
	WindowRecoveryWindow *win = &entry->win;
	WindowRect live;
	gint ix, iy, title_h = 14 * scale, drag_w;

	if (!measure_widget(widget, fallback_skin_w * scale,
			    fallback_skin_h * scale, &live))
		return;
	intended_xy(role, &ix, &iy);
	drag_w = MAX(0, live.width - (drag_left + drag_right) * scale);
	win->role = role;
	win->present = TRUE;
	win->rect = (WindowRect) { ix, iy, live.width, live.height };
	win->drag_region = (WindowRect) {
		ix + drag_left * scale, iy, drag_w, title_h
	};
	win->titlebar_height = title_h;
	win->scale = scale;
	entry->widget = widget;
	entry->role = role;
	entry->width = live.width;
	entry->height = live.height;
	entry->fallback_w = fallback_skin_w * scale;
	entry->fallback_h = fallback_skin_h * scale;
	(*count)++;
}

static void add_cover_entry(RecoveryEntry *entries, gint *count,
			    CvrLayoutPlugin *cvr)
{
	RecoveryEntry *entry;
	WindowRecoveryWindow *win;
	WindowRect live;
	gint scale = MAX(cfg.doublesize + 1, 1);
	gint left = 0, top = 0, width = 0, height = 0, bar_scale = 1;
	GtkWidget *widget;
	gint ix, iy;

	if (!cvr || !cvr->get_window)
		return;
	widget = cvr->get_window();
	if (!measure_widget(widget, cfg.cover_width * scale,
			    cfg.cover_height * scale, &live))
		return;
	if (cvr->get_drag_bar)
		cvr->get_drag_bar(&left, &top, &width, &height, &bar_scale);
	if (width <= 0 || height <= 0)
	{
		left = 0;
		top = 0;
		width = MAX(0, live.width - 39 * scale);
		height = 40 * scale;
		bar_scale = scale;
	}
	if (cfg.cover_geometry_state == WINDOW_GEOMETRY_VALID)
	{
		ix = cfg.cover_x;
		iy = cfg.cover_y;
	}
	else
	{
		ix = live.x;
		iy = live.y;
	}
	entry = &entries[*count];
	win = &entry->win;
	entry->widget = widget;
	entry->role = WINDOW_RECOVERY_ROLE_COVER;
	entry->width = live.width;
	entry->height = live.height;
	entry->fallback_w = cfg.cover_width * scale;
	entry->fallback_h = cfg.cover_height * scale;
	entry->has_drag = TRUE;
	win->rect = (WindowRect) { ix, iy, live.width, live.height };
	win->role = WINDOW_RECOVERY_ROLE_COVER;
	win->present = TRUE;
	win->drag_region = (WindowRect) {
		ix + left, iy + top, width, height
	};
	win->titlebar_height = height;
	win->scale = bar_scale;
	(*count)++;
}

static void fill_saved(const RecoveryEntry *entries, gint count,
		       WindowRecoverySaved *saved)
{
	gint i;

	for (i = 0; i < count; i++)
	{
		const WindowPositionMeta *meta =
			&cfg.position_meta[entries[i].role];

		saved[i].has_recovery = meta->recovery_present;
		saved[i].x = meta->recovery_x;
		saved[i].y = meta->recovery_y;
	}
}

static gboolean same_recovery(const WindowRecoveryResult *res, gint role)
{
	const WindowPositionMeta *meta = &cfg.position_meta[role];

	return meta->recovery_present == res->has_recovery &&
		(!res->has_recovery ||
		 (meta->recovery_x == res->recovery.x &&
		  meta->recovery_y == res->recovery.y));
}

static gboolean apply_core(const RecoveryEntry *entry,
			   const WindowRecoveryResult *res)
{
	gint x, y;
	gboolean changed = FALSE;

	dock_get_widget_pos(entry->widget, &x, &y);
	if (x != res->rect.x || y != res->rect.y)
	{
		dock_set_uposition(entry->widget, res->rect.x, res->rect.y);
		changed = TRUE;
	}
	if (!same_recovery(res, entry->role))
		changed = TRUE;
	if (res->has_recovery)
		window_positions_record_recovery(&cfg, entry->role,
						 res->recovery.x,
						 res->recovery.y);
	else
	{
		window_positions_clear_recovery(&cfg, entry->role);
		window_positions_set_display(&cfg, entry->role,
					     res->rect.x, res->rect.y);
	}
	return changed;
}

static void apply_cover(const RecoveryEntry *entry,
			const WindowRecoveryResult *res, CvrLayoutPlugin *cvr)
{
	gint scale = MAX(cfg.doublesize + 1, 1);
	gint skin_w = MAX(1, (gint) rint((gdouble) entry->width / scale));
	gint skin_h = MAX(1, (gint) rint((gdouble) entry->height / scale));

	if (res->has_recovery)
		window_positions_record_recovery(&cfg,
						 WINDOW_RECOVERY_ROLE_COVER,
						 res->recovery.x,
						 res->recovery.y);
	else
	{
		window_positions_clear_recovery(&cfg,
						WINDOW_RECOVERY_ROLE_COVER);
		window_positions_set_display(&cfg,
					     WINDOW_RECOVERY_ROLE_COVER,
					     res->rect.x, res->rect.y);
	}
	cfg.cover_apply_recovery = res->has_recovery;
	cvr->apply_geometry(res->rect.x, res->rect.y, skin_w, skin_h);
	cfg.cover_apply_recovery = FALSE;
}

gboolean window_recovery_refresh_live(void)
{
	RecoveryEntry entries[4];
	WindowRecoveryWindow windows[4];
	WindowRecoverySaved saved[4];
	WindowRecoveryInput input;
	WindowRecoveryResult results[4];
	CvrLayoutPlugin cvr, *cvr_ptr = NULL;
	GArray *workareas;
	gint gscale = MAX(cfg.doublesize + 1, 1);
	gint eqscale = MAX(EQUALIZER_SCALE + 1, 1);
	gint count = 0, i;
	gboolean changed = FALSE;

	if (!mainwin || !main_sw)
		return FALSE;
	memset(entries, 0, sizeof (entries));
	memset(&cvr, 0, sizeof (cvr));
	window_positions_resolve_intended(&cfg);
	window_positions_resolve_recoveries(&cfg);
	if (cvr_layout_resolve_plugin(&cvr) &&
	    cvr_layout_plugin_active(cvr.plugin))
		cvr_ptr = &cvr;
	add_core_entry(entries, &count, mainwin, WINDOW_RECOVERY_ROLE_PLAYER,
		       gscale, 275, cfg.player_shaded ? 14 : 116, 15, 31);
	add_core_entry(entries, &count, equalizerwin,
		       WINDOW_RECOVERY_ROLE_EQUALIZER, eqscale, 275,
		       cfg.equalizer_shaded ? 14 : 116, 0, 21);
	add_core_entry(entries, &count, playlistwin,
		       WINDOW_RECOVERY_ROLE_PLAYLIST, gscale,
		       cfg.playlist_width,
		       cfg.playlist_shaded ? 14 : cfg.playlist_height, 0, 21);
	if (cvr_ptr)
		add_cover_entry(entries, &count, cvr_ptr);
	if (count == 0)
		return FALSE;
	for (i = 0; i < count; i++)
		windows[i] = entries[i].win;
	fill_saved(entries, count, saved);
	workareas = window_recovery_collect_workareas();
	input.workareas = (const WindowRect *) workareas->data;
	input.workarea_count = (gint) workareas->len;
	input.windows = windows;
	input.count = count;
	window_recovery_decide(&input, saved, results);
	for (i = 0; i < count; i++)
	{
		if (entries[i].role == WINDOW_RECOVERY_ROLE_COVER)
		{
			if (!same_recovery(&results[i], entries[i].role) ||
			    results[i].moved)
				changed = TRUE;
			apply_cover(&entries[i], &results[i], cvr_ptr);
		}
		else if (apply_core(&entries[i], &results[i]))
			changed = TRUE;
	}
	g_array_free(workareas, TRUE);
	return changed;
}

void window_recovery_bring_into_view(void)
{
	window_placement_cancel_pending();
	if (window_recovery_refresh_live())
		save_config();
}
