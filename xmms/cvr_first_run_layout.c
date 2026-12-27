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
#include "cvr_default.h"
#include "cvr_first_run_layout.h"
#include "cvr_layout_common.h"
#include "dock.h"
#include "util_scale.h"
#include <math.h>
#include <string.h>

#define LAYOUT_POLL_MS 20
#define LAYOUT_MAX_TICKS 250
#define LAYOUT_REAPPLY_TICKS 25
#define LAYOUT_STABLE_NEEDED 5

typedef struct
{
	guint ticks;
	guint stable_reads;
	guint since_apply;
	gboolean applied_once;
} FreshLayoutJob;

static FreshLayoutJob layout_job;
static CvrLayoutPlugin layout_cvr;
static guint layout_source_id;

static GdkRectangle primary_workarea(void)
{
	GdkDisplay *display = gdk_display_get_default();
	GdkRectangle area = { 0, 0, 1280, 1024 };

	if (display)
	{
		GdkMonitor *monitor = g_list_model_get_item(
			gdk_display_get_monitors(display), 0);

		if (monitor)
		{
			if (GDK_IS_X11_MONITOR(monitor))
				gdk_x11_monitor_get_workarea(monitor, &area);
			if (area.width <= 0 || area.height <= 0)
				gdk_monitor_get_geometry(monitor, &area);
			g_object_unref(monitor);
		}
	}
	return area;
}

static gboolean window_rect(GtkWidget *window, GdkRectangle *rect)
{
	GdkDisplay *display = gdk_display_get_default();
	GdkSurface *surface;
	Display *dpy;
	XWindowAttributes attrs;
	Window xwin, root, child;
	int x, y;

	if (!window || !GTK_IS_NATIVE(window) ||
	    !gtk_widget_get_mapped(window) || !display || !rect)
		return FALSE;
	surface = gtk_native_get_surface(GTK_NATIVE(window));
	if (!surface || !GDK_IS_X11_SURFACE(surface))
		return FALSE;
	dpy = GDK_DISPLAY_XDISPLAY(display);
	xwin = GDK_SURFACE_XID(surface);
	root = gdk_x11_display_get_xrootwindow(display);
	if (!XGetWindowAttributes(dpy, xwin, &attrs) ||
	    !XTranslateCoordinates(dpy, xwin, root, 0, 0, &x, &y, &child))
		return FALSE;
	*rect = (GdkRectangle) { x, y, attrs.width, attrs.height };
	return rect->width > 0 && rect->height > 0;
}

static GtkWidget *cvr_window_widget(void)
{
	if (!cvr_layout_plugin_active(layout_cvr.plugin))
		return NULL;
	return layout_cvr.get_window();
}

static gboolean place_cvr(gint x, gint y, gint skin_w, gint skin_h)
{
	if (!cvr_layout_plugin_active(layout_cvr.plugin) ||
	    !layout_cvr.apply_geometry)
		return FALSE;
	layout_cvr.apply_geometry(x, y, skin_w, skin_h);
	if (gdk_display_get_default())
		gdk_display_sync(gdk_display_get_default());
	return TRUE;
}

void cvr_first_run_layout_initial(gint scale)
{
	GdkRectangle workarea = primary_workarea();
	CvrDefaultLayout layout;

	cvr_default_fresh_layout(scale, cfg.playlist_height, &workarea,
				 &layout);
	cfg.player_x = layout.main_rect.x;
	cfg.player_y = layout.main_rect.y;
	cfg.equalizer_x = layout.equalizer_rect.x;
	cfg.equalizer_y = layout.equalizer_rect.y;
	cfg.equalizer_visible = TRUE;
	cfg.playlist_x = layout.playlist_rect.x;
	cfg.playlist_y = layout.playlist_rect.y;
	cfg.playlist_width = XMMS_FIRST_RUN_PLAYLIST_WIDTH;
	cfg.playlist_visible = TRUE;
	cfg.player_display_x = cfg.player_x;
	cfg.player_display_y = cfg.player_y;
	cfg.equalizer_display_x = cfg.equalizer_x;
	cfg.equalizer_display_y = cfg.equalizer_y;
	cfg.playlist_display_x = cfg.playlist_x;
	cfg.playlist_display_y = cfg.playlist_y;
}

static gboolean measure_four(GdkRectangle *main_r, GdkRectangle *eq_r,
			     GdkRectangle *pl_r, GdkRectangle *cvr_r)
{
	GtkWidget *cvr_w = cvr_window_widget();

	if (!window_rect(mainwin, main_r) ||
	    !window_rect(equalizerwin, eq_r) ||
	    !window_rect(playlistwin, pl_r))
		return FALSE;
	return cvr_w && window_rect(cvr_w, cvr_r);
}

static gboolean seams_match(const GdkRectangle *main_r,
			    const GdkRectangle *eq_r,
			    const GdkRectangle *pl_r,
			    const GdkRectangle *cvr_r,
			    const CvrDefaultSeams *seams)
{
	return eq_r->x == seams->equalizer_rect.x &&
		eq_r->y == seams->equalizer_rect.y &&
		eq_r->width == seams->equalizer_rect.width &&
		eq_r->height == seams->equalizer_rect.height &&
		pl_r->x == seams->playlist_rect.x &&
		pl_r->y == seams->playlist_rect.y &&
		cvr_r->x == seams->cvr_pixel_rect.x &&
		cvr_r->y == seams->cvr_pixel_rect.y &&
		cvr_r->x + cvr_r->width == pl_r->x + pl_r->width &&
		cvr_r->y + cvr_r->height == pl_r->y;
}

static void apply_alignment(const CvrDefaultSeams *seams)
{
	dock_set_uposition(equalizerwin, seams->equalizer_rect.x,
			   seams->equalizer_rect.y);
	dock_set_uposition(playlistwin, seams->playlist_rect.x,
			   seams->playlist_rect.y);
	cfg.equalizer_x = seams->equalizer_rect.x;
	cfg.equalizer_y = seams->equalizer_rect.y;
	cfg.playlist_x = seams->playlist_rect.x;
	cfg.playlist_y = seams->playlist_rect.y;
	cfg.equalizer_display_x = cfg.equalizer_x;
	cfg.equalizer_display_y = cfg.equalizer_y;
	cfg.playlist_display_x = cfg.playlist_x;
	cfg.playlist_display_y = cfg.playlist_y;
	place_cvr(seams->cvr_pixel_rect.x, seams->cvr_pixel_rect.y,
		  seams->cvr_skin_width, seams->cvr_skin_height);
}

static void finish_layout(void)
{
	GdkRectangle main_r, eq_r, pl_r, cvr_r;
	gint scale = MAX(cfg.doublesize + 1, 1);

	if (measure_four(&main_r, &eq_r, &pl_r, &cvr_r))
	{
		gint skin_w = (gint) rint((gdouble) cvr_r.width / scale);
		gint skin_h = (gint) rint((gdouble) cvr_r.height / scale);

		cfg.player_x = main_r.x;
		cfg.player_y = main_r.y;
		cfg.equalizer_x = eq_r.x;
		cfg.equalizer_y = eq_r.y;
		cfg.playlist_x = pl_r.x;
		cfg.playlist_y = pl_r.y;
		cfg.player_display_x = main_r.x;
		cfg.player_display_y = main_r.y;
		cfg.equalizer_display_x = eq_r.x;
		cfg.equalizer_display_y = eq_r.y;
		cfg.playlist_display_x = pl_r.x;
		cfg.playlist_display_y = pl_r.y;
		place_cvr(cvr_r.x, cvr_r.y, skin_w, skin_h);
	}
	save_config();
}

static gboolean layout_stop(void)
{
	layout_source_id = 0;
	return G_SOURCE_REMOVE;
}

static gboolean layout_tick(gpointer data)
{
	FreshLayoutJob *job = data;
	GdkRectangle main_r, eq_r, pl_r, cvr_r;
	CvrDefaultSeams seams;
	gint scale = MAX(cfg.doublesize + 1, 1);

	if (xmms_quitting)
		return layout_stop();
	job->ticks++;
	job->since_apply++;
	if (!measure_four(&main_r, &eq_r, &pl_r, &cvr_r))
	{
		if (job->ticks < LAYOUT_MAX_TICKS)
			return G_SOURCE_CONTINUE;
		return layout_stop();
	}

	cvr_default_align_measured(&main_r, &eq_r, &pl_r, scale, &seams);
	if (!seams_match(&main_r, &eq_r, &pl_r, &cvr_r, &seams))
	{
		job->stable_reads = 0;
		if (!job->applied_once ||
		    job->since_apply >= LAYOUT_REAPPLY_TICKS ||
		    job->ticks >= LAYOUT_MAX_TICKS)
		{
			apply_alignment(&seams);
			job->applied_once = TRUE;
			job->since_apply = 0;
		}
		if (job->ticks >= LAYOUT_MAX_TICKS)
		{
			save_config();
			return layout_stop();
		}
		return G_SOURCE_CONTINUE;
	}

	job->stable_reads++;
	if (job->stable_reads >= LAYOUT_STABLE_NEEDED)
	{
		finish_layout();
		return layout_stop();
	}
	return G_SOURCE_CONTINUE;
}

void cvr_first_run_layout_schedule_startup(void)
{
	cvr_first_run_layout_cancel_startup();
	if (!xmms_first_run || !cvr_layout_resolve_plugin(&layout_cvr))
		return;
	memset(&layout_job, 0, sizeof(layout_job));
	layout_source_id = g_timeout_add(LAYOUT_POLL_MS, layout_tick, &layout_job);
}

void cvr_first_run_layout_cancel_startup(void)
{
	g_clear_handle_id(&layout_source_id, g_source_remove);
}
