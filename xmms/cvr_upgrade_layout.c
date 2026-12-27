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
#include "cvr_upgrade_layout.h"
#include "cvr_default.h"
#include "cvr_layout_common.h"
#include "dock.h"
#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"

#include <gdk/gdk.h>
#include <gdk/x11/gdkx.h>
#include <X11/Xlib.h>
#include <string.h>

#define UPGRADE_TICK_MS 30
#define UPGRADE_MAX_ATTEMPTS 200
#define UPGRADE_STABLE_READS 3

typedef struct
{
	CvrLayoutPlugin cvr;
	gboolean size_requested;
	gboolean force_size;
	gint target_w, target_h;
	gint attempts;
	gint core_stable_reads;
	gint cvr_stable_reads;
	CvrUpgradeRect prev_main;
	CvrUpgradeRect prev_eq;
	CvrUpgradeRect prev_pl;
	gint prev_cvr_w, prev_cvr_h;
} CvrUpgradeTask;

static CvrUpgradeTask upgrade_task;
static guint upgrade_source_id;

static gboolean cvr_upgrade_stop(void)
{
	upgrade_source_id = 0;
	return G_SOURCE_REMOVE;
}

void cvr_upgrade_cancel_placement(void)
{
	g_clear_handle_id(&upgrade_source_id, g_source_remove);
}

static CvrUpgradeRect measure_widget(GtkWidget *w)
{
	CvrUpgradeRect r = { 0, 0, 0, 0 };

	if (!w)
		return r;
	dock_get_widget_pos(w, &r.x, &r.y);
	dock_get_widget_size(w, &r.width, &r.height);
	return r;
}

static gboolean rect_same_geometry(const CvrUpgradeRect *a,
				   const CvrUpgradeRect *b)
{
	return a->x == b->x && a->y == b->y &&
	       a->width == b->width && a->height == b->height;
}

static CvrUpgradeRect monitor_workarea_for_main(const CvrUpgradeRect *main_rect)
{
	GtkWidget *mw = mainwin;
	GdkSurface *surface = mw && GTK_IS_NATIVE(mw) &&
		gtk_native_get_surface(GTK_NATIVE(mw)) ?
		gtk_native_get_surface(GTK_NATIVE(mw)) : NULL;
	GdkDisplay *display = surface ? gdk_surface_get_display(surface) :
		gdk_display_get_default();
	CvrUpgradeRect *monitors = NULL, *workareas = NULL, wa;
	gint i, n = 0;

	if (display)
	{
		GListModel *model = gdk_display_get_monitors(display);

		n = model ? (gint) g_list_model_get_n_items(model) : 0;
		monitors = g_new0(CvrUpgradeRect, MAX(n, 1));
		workareas = g_new0(CvrUpgradeRect, MAX(n, 1));
		for (i = 0; i < n; i++)
		{
			GdkMonitor *m = g_list_model_get_item(model, i);
			GdkRectangle g, w = { 0, 0, 0, 0 };

			if (!m)
				continue;
			gdk_monitor_get_geometry(m, &g);
			if (GDK_IS_X11_MONITOR(m))
				gdk_x11_monitor_get_workarea(m, &w);
			else
				w = g;
			g_object_unref(m);
			monitors[i] = (CvrUpgradeRect) { g.x, g.y, g.width, g.height };
			workareas[i] = (CvrUpgradeRect) { w.x, w.y, w.width, w.height };
		}
		if (n == 0)
		{
			if (GDK_IS_X11_DISPLAY(display))
			{
				Display *dpy = GDK_DISPLAY_XDISPLAY(display);

				monitors[0] = (CvrUpgradeRect) { 0, 0,
					DisplayWidth(dpy, DefaultScreen(dpy)),
					DisplayHeight(dpy, DefaultScreen(dpy)) };
			}
			else
			{
				monitors[0] = (CvrUpgradeRect) { 0, 0, 1920, 1080 };
			}
			workareas[0] = monitors[0];
			n = 1;
		}
	}

	wa = cvr_upgrade_monitor_workarea(monitors, workareas, n, main_rect);
	g_free(monitors);
	g_free(workareas);
	return wa;
}

static gboolean upgrade_placement_tick(gpointer data)
{
	CvrUpgradeTask *task = data;
	CvrUpgradeGeometryInput in;
	CvrUpgradePlacement place;
	CvrUpgradeRect main_r, eq_r, pl_r, cvr_r, wa;
	GtkWidget *cvr_win;
	gboolean main_vis, eq_vis, pl_vis, size_ready;
	gint scale = MAX(cfg.doublesize + 1, 1);

	task->attempts++;
	if (xmms_quitting || task->attempts > UPGRADE_MAX_ATTEMPTS ||
	    !cvr_layout_plugin_active(task->cvr.plugin))
		return cvr_upgrade_stop();

	cvr_win = task->cvr.get_window();
	main_vis = mainwin && gtk_widget_get_mapped(mainwin);
	eq_vis = equalizerwin && gtk_widget_get_mapped(equalizerwin);
	pl_vis = playlistwin && gtk_widget_get_mapped(playlistwin);

	if (!cvr_win || !gtk_widget_get_mapped(cvr_win))
		return G_SOURCE_CONTINUE;

	main_r = measure_widget(mainwin);
	eq_r = measure_widget(equalizerwin);
	pl_r = measure_widget(playlistwin);
	cvr_r = measure_widget(cvr_win);

	if (rect_same_geometry(&main_r, &task->prev_main) &&
	    (!eq_vis || rect_same_geometry(&eq_r, &task->prev_eq)) &&
	    (!pl_vis || rect_same_geometry(&pl_r, &task->prev_pl)))
		task->core_stable_reads++;
	else
		task->core_stable_reads = 0;
	task->prev_main = main_r;
	task->prev_eq = eq_r;
	task->prev_pl = pl_r;

	if (task->core_stable_reads < UPGRADE_STABLE_READS &&
	    task->attempts < UPGRADE_MAX_ATTEMPTS - 20)
		return G_SOURCE_CONTINUE;

	if (!task->size_requested)
	{
		if (task->force_size)
			task->cvr.apply_size(task->target_w,
					     task->target_h);
		task->size_requested = TRUE;
		task->cvr_stable_reads = 0;
		task->prev_cvr_w = cvr_r.width;
		task->prev_cvr_h = cvr_r.height;
		return G_SOURCE_CONTINUE;
	}

	if (task->force_size)
		size_ready = cvr_r.width == task->target_w * scale &&
			cvr_r.height == task->target_h * scale;
	else
		size_ready = TRUE;
	if (size_ready && cvr_r.width == task->prev_cvr_w &&
	    cvr_r.height == task->prev_cvr_h)
		task->cvr_stable_reads++;
	else
		task->cvr_stable_reads = 0;
	task->prev_cvr_w = cvr_r.width;
	task->prev_cvr_h = cvr_r.height;

	if (task->cvr_stable_reads < UPGRADE_STABLE_READS &&
	    task->attempts < UPGRADE_MAX_ATTEMPTS - 5)
		return G_SOURCE_CONTINUE;

	wa = monitor_workarea_for_main(&main_r);
	memset(&in, 0, sizeof (in));
	in.workarea = wa;
	in.main_rect = main_r;
	in.equalizer_rect = eq_r;
	in.playlist_rect = pl_r;
	in.main_visible = main_vis;
	in.equalizer_visible = eq_vis;
	in.playlist_visible = pl_vis;
	in.cvr_width = cvr_r.width > 0 ? cvr_r.width : task->target_w * scale;
	in.cvr_height = cvr_r.height > 0 ? cvr_r.height :
		task->target_h * scale;

	place = cvr_upgrade_choose_placement(&in);
	if (place.place)
	{
		gint skin_w = task->force_size ? task->target_w :
			MAX(1, (gint) rint((gdouble) cvr_r.width / scale));
		gint skin_h = task->force_size ? task->target_h :
			MAX(1, (gint) rint((gdouble) cvr_r.height / scale));

		task->cvr.apply_geometry(place.rect.x, place.rect.y,
					 skin_w, skin_h);
		gdk_display_flush(gdk_display_get_default());
		save_config();
	}

	return cvr_upgrade_stop();
}

void cvr_upgrade_schedule_placement(void)
{
	gboolean upgrade;

	cvr_upgrade_cancel_placement();
	if (xmms_quitting || !cfg.save_window_position)
		return;
	memset(&upgrade_task, 0, sizeof (upgrade_task));
	if (!cvr_layout_resolve_plugin(&upgrade_task.cvr) ||
	    !cvr_layout_plugin_active(upgrade_task.cvr.plugin))
		return;
	upgrade = cvr_default_auto_enabled();
	if (upgrade)
	{
		if (cfg.cover_geometry_state == WINDOW_GEOMETRY_VALID &&
		    cfg.cover_dims_present)
			return;
		upgrade_task.force_size = TRUE;
		upgrade_task.target_w = CVR_UPGRADE_SKIN_WIDTH;
		upgrade_task.target_h = CVR_UPGRADE_SKIN_HEIGHT;
		upgrade_task.size_requested = FALSE;
	}
	else
	{
		if (cfg.cover_geometry_state == WINDOW_GEOMETRY_VALID)
			return;
		upgrade_task.force_size = FALSE;
		upgrade_task.target_w = cfg.cover_width > 0 ?
			cfg.cover_width : CVR_UPGRADE_SKIN_WIDTH;
		upgrade_task.target_h = cfg.cover_height > 0 ?
			cfg.cover_height : CVR_UPGRADE_SKIN_HEIGHT;
		upgrade_task.size_requested = TRUE;
	}
	upgrade_source_id = g_timeout_add(UPGRADE_TICK_MS, upgrade_placement_tick,
					  &upgrade_task);
}
