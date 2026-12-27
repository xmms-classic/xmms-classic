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
#include "window_recovery.h"
#include "window_recovery_command.h"
#include <string.h>

typedef struct
{
	GtkWidget *widget;
	WindowRecoveryWindow win;
	gint core_index;
}
RecoveryEntry;

static void append_workarea(GArray *areas, GdkMonitor *monitor)
{
	GdkRectangle geometry = { 0, 0, 0, 0 };
	GdkRectangle workarea = { 0, 0, 0, 0 };

	if (!monitor)
		return;
	gdk_monitor_get_geometry(monitor, &geometry);
	if (GDK_IS_X11_MONITOR(monitor))
		gdk_x11_monitor_get_workarea(monitor, &workarea);
	if (workarea.width <= 0 || workarea.height <= 0)
		workarea = geometry;
	if (workarea.width > 0 && workarea.height > 0)
	{
		WindowRect rect = {
			workarea.x, workarea.y, workarea.width, workarea.height
		};

		g_array_append_val(areas, rect);
	}
}

static GArray *collect_workareas(void)
{
	GArray *areas = g_array_new(FALSE, FALSE, sizeof (WindowRect));
	GdkDisplay *display = gdk_display_get_default();

	if (display)
	{
		GListModel *monitors = gdk_display_get_monitors(display);
		guint n = monitors ? g_list_model_get_n_items(monitors) : 0;
		guint i;

		for (i = 0; i < n; i++)
		{
			GdkMonitor *monitor = g_list_model_get_item(monitors, i);

			append_workarea(areas, monitor);
			g_clear_object(&monitor);
		}
	}
	if (areas->len == 0)
	{
		WindowRect fallback = { 0, 0, 1280, 1024 };

		g_array_append_val(areas, fallback);
	}
	return areas;
}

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

static void add_core_entry(RecoveryEntry *entries, gint *count,
			   GtkWidget *widget, WindowRecoveryRole role,
			   gint core_index, gint scale, gint fallback_w,
			   gint fallback_h, gint drag_left, gint drag_right)
{
	RecoveryEntry *entry = &entries[*count];
	WindowRecoveryWindow *win = &entry->win;
	gint title_h = 14 * scale;
	gint drag_x = drag_left * scale;
	gint drag_w;

	if (!measure_widget(widget, fallback_w, fallback_h, &win->rect))
		return;
	drag_w = MAX(0, win->rect.width - (drag_left + drag_right) * scale);
	win->role = role;
	win->present = TRUE;
	win->drag_region = (WindowRect) {
		win->rect.x + drag_x, win->rect.y, drag_w, title_h
	};
	win->titlebar_height = title_h;
	win->scale = scale;
	entry->widget = widget;
	entry->core_index = core_index;
	(*count)++;
}

static void add_cover_entry(RecoveryEntry *entries, gint *count)
{
	CvrLayoutPlugin cvr;
	GtkWidget *widget;
	WindowRect rect;
	gint scale, left = 0, top = 0, width = 0, height = 0, bar_scale = 1;
	RecoveryEntry *entry;

	if (!cvr_layout_resolve_plugin(&cvr) ||
	    !cvr_layout_plugin_active(cvr.plugin))
		return;
	widget = cvr.get_window ? cvr.get_window() : NULL;
	scale = MAX(cfg.doublesize + 1, 1);
	if (!measure_widget(widget, cfg.cover_width * scale,
			    cfg.cover_height * scale, &rect))
		return;
	if (cvr.get_drag_bar)
		cvr.get_drag_bar(&left, &top, &width, &height, &bar_scale);
	if (width <= 0 || height <= 0)
	{
		left = 0;
		top = 0;
		width = MAX(0, rect.width - 39 * scale);
		height = 40 * scale;
		bar_scale = scale;
	}
	entry = &entries[*count];
	entry->widget = widget;
	entry->core_index = -1;
	entry->win.rect = rect;
	entry->win.role = WINDOW_RECOVERY_ROLE_COVER;
	entry->win.present = TRUE;
	entry->win.drag_region = (WindowRect) {
		rect.x + left, rect.y + top, width, height
	};
	entry->win.titlebar_height = height;
	entry->win.scale = bar_scale;
	(*count)++;
}

static void apply_entry(RecoveryEntry *entry, const WindowRecoveryResult *res)
{
	dock_set_uposition(entry->widget, res->rect.x, res->rect.y);
	if (entry->core_index == 0)
	{
		cfg.player_x = res->rect.x;
		cfg.player_y = res->rect.y;
	}
	else if (entry->core_index == 1)
	{
		cfg.equalizer_x = res->rect.x;
		cfg.equalizer_y = res->rect.y;
	}
	else if (entry->core_index == 2)
	{
		cfg.playlist_x = res->rect.x;
		cfg.playlist_y = res->rect.y;
	}
}

void window_recovery_bring_into_view(void)
{
	RecoveryEntry entries[4];
	WindowRecoveryWindow windows[4];
	WindowRecoveryInput input;
	WindowRecoveryResult results[4];
	GArray *workareas;
	gint gscale = MAX(cfg.doublesize + 1, 1);
	gint eqscale = MAX(EQUALIZER_SCALE + 1, 1);
	gint count = 0, i;

	if (!mainwin || !main_sw)
		return;
	memset(entries, 0, sizeof (entries));
	add_core_entry(entries, &count, mainwin, WINDOW_RECOVERY_ROLE_PLAYER,
		       0, gscale, 275 * gscale,
		       (cfg.player_shaded ? 14 : 116) * gscale, 15, 31);
	add_core_entry(entries, &count, equalizerwin,
		       WINDOW_RECOVERY_ROLE_EQUALIZER, 1, eqscale,
		       275 * eqscale,
		       (cfg.equalizer_shaded ? 14 : 116) * eqscale, 0, 21);
	add_core_entry(entries, &count, playlistwin,
		       WINDOW_RECOVERY_ROLE_PLAYLIST, 2, gscale,
		       cfg.playlist_width * gscale,
		       (cfg.playlist_shaded ? 14 : cfg.playlist_height) * gscale,
		       0, 21);
	add_cover_entry(entries, &count);
	if (count == 0)
		return;
	for (i = 0; i < count; i++)
		windows[i] = entries[i].win;
	workareas = collect_workareas();
	input.workareas = (const WindowRect *) workareas->data;
	input.workarea_count = (gint) workareas->len;
	input.windows = windows;
	input.count = count;
	window_recovery_plan(&input, results);
	for (i = 0; i < count; i++)
		if (results[i].moved)
			apply_entry(&entries[i], &results[i]);
	g_array_free(workareas, TRUE);
}
