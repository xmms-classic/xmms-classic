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
#include "cvr_default_layout.h"
#include "dock.h"
#include "general.h"
#include "plugin.h"
#include "util_scale.h"
#include <gmodule.h>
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

typedef void (*CvrApplyLayoutFn) (gint, gint, gint, gint);
typedef GtkWidget *(*CvrGetWindowFn) (void);

static GeneralPlugin *find_cvr_general_plugin(void)
{
	GList *node;

	for (node = get_general_enabled_list(); node; node = node->next)
	{
		GeneralPlugin *gp = node->data;

		if (gp && gp->handle && gp->filename &&
		    strcmp(g_basename(gp->filename),
			   CVR_DEFAULT_PLUGIN_BASENAME) == 0)
			return gp;
	}
	return NULL;
}

static gboolean lookup_cvr_symbol(const gchar *name, gpointer *symbol_out)
{
	GeneralPlugin *gp = find_cvr_general_plugin();

	*symbol_out = NULL;
	if (!gp || !g_module_supported())
		return FALSE;
	return g_module_symbol(gp->handle, (const gchar *) name, symbol_out);
}

static GdkRectangle monitor_workarea_rect(GdkMonitor *monitor)
{
	GdkRectangle area = { 0, 0, 0, 0 };

	if (!monitor)
		return area;
	if (GDK_IS_X11_MONITOR(monitor))
		gdk_x11_monitor_get_workarea(monitor, &area);
	if (area.width <= 0 || area.height <= 0)
		gdk_monitor_get_geometry(monitor, &area);
	return area;
}

GdkRectangle cvr_layout_primary_workarea(void)
{
	GdkDisplay *display = gdk_display_get_default();
	GdkRectangle area = { 0, 0, 1280, 1024 };

	if (display)
	{
		GdkMonitor *monitor = g_list_model_get_item(
			gdk_display_get_monitors(display), 0);

		if (monitor)
		{
			area = monitor_workarea_rect(monitor);
			g_object_unref(monitor);
		}
	}
	return area;
}

static GdkMonitor *monitor_ref_at_point(GdkDisplay *display, gint x, gint y)
{
	GListModel *monitors = gdk_display_get_monitors(display);
	guint i, count = g_list_model_get_n_items(monitors);

	for (i = 0; i < count; i++)
	{
		GdkMonitor *monitor = g_list_model_get_item(monitors, i);
		GdkRectangle geom;

		if (monitor)
		{
			gdk_monitor_get_geometry(monitor, &geom);
			if (gdk_rectangle_contains_point(&geom, x, y))
				return monitor;
			g_object_unref(monitor);
		}
	}
	return NULL;
}

GdkRectangle cvr_layout_window_workarea(GtkWidget *window)
{
	GdkDisplay *display = gdk_display_get_default();
	GdkMonitor *monitor = NULL;
	GdkRectangle rect;
	gboolean monitor_owned = FALSE;

	if (display && window && GTK_IS_NATIVE(window))
	{
		GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(window));

		if (surface)
			monitor = gdk_display_get_monitor_at_surface(display,
								   surface);
	}
	if (!monitor && display && cvr_layout_window_rect(window, &rect))
	{
		monitor = monitor_ref_at_point(display,
					       rect.x + rect.width / 2,
					       rect.y + rect.height / 2);
		monitor_owned = TRUE;
	}
	if (monitor)
	{
		GdkRectangle area = monitor_workarea_rect(monitor);

		if (monitor_owned)
			g_object_unref(monitor);
		return area;
	}
	return cvr_layout_primary_workarea();
}

gboolean cvr_layout_window_rect(GtkWidget *window, GdkRectangle *rect)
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

GtkWidget *cvr_layout_cvr_window(void)
{
	union
	{
		gpointer symbol;
		CvrGetWindowFn fn;
	} cast = { 0 };
	GList *node;

	if (lookup_cvr_symbol("cvr_plugin_get_window", &cast.symbol) &&
	    cast.fn)
		return cast.fn();
	for (node = dock_window_list; node; node = node->next)
	{
		GtkWidget *w = node->data;

		if (GTK_IS_WINDOW(w) && g_strcmp0(gtk_window_get_title(
			GTK_WINDOW(w)), "CoverViewerXP") == 0)
			return w;
	}
	return NULL;
}

gboolean cvr_layout_place_cvr(gint x, gint y, gint skin_w, gint skin_h)
{
	union
	{
		gpointer symbol;
		CvrApplyLayoutFn fn;
	} cast = { 0 };

	if (!lookup_cvr_symbol("cvr_plugin_apply_layout", &cast.symbol) ||
	    !cast.fn)
		return FALSE;
	cast.fn(x, y, skin_w, skin_h);
	return TRUE;
}

void cvr_default_layout_first_run(gint scale)
{
	GdkRectangle workarea = cvr_layout_primary_workarea();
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
}

static gboolean measure_core_three(GdkRectangle *main_r, GdkRectangle *eq_r,
				   GdkRectangle *pl_r, GdkRectangle *cvr_r)
{
	GtkWidget *cvr_w = cvr_layout_cvr_window();

	if (!cvr_layout_window_rect(mainwin, main_r) ||
	    !cvr_layout_window_rect(equalizerwin, eq_r) ||
	    !cvr_layout_window_rect(playlistwin, pl_r))
		return FALSE;
	return cvr_w && cvr_layout_window_rect(cvr_w, cvr_r);
}

static gboolean measured_seams_match(const GdkRectangle *main_r,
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
		cvr_r->x + cvr_r->width ==
			pl_r->x + pl_r->width &&
		cvr_r->y + cvr_r->height == pl_r->y;
}

static void apply_measured_alignment(const CvrDefaultSeams *seams)
{
	dock_set_uposition(equalizerwin, seams->equalizer_rect.x,
			   seams->equalizer_rect.y);
	dock_set_uposition(playlistwin, seams->playlist_rect.x,
			   seams->playlist_rect.y);
	cfg.equalizer_x = seams->equalizer_rect.x;
	cfg.equalizer_y = seams->equalizer_rect.y;
	cfg.playlist_x = seams->playlist_rect.x;
	cfg.playlist_y = seams->playlist_rect.y;
	cvr_layout_place_cvr(seams->cvr_pixel_rect.x,
			     seams->cvr_pixel_rect.y,
			     seams->cvr_skin_width,
			     seams->cvr_skin_height);
}

static FreshLayoutJob layout_job;

static void finish_fresh_layout(void)
{
	GdkRectangle main_r, eq_r, pl_r, cvr_r;
	gint scale = MAX(cfg.doublesize + 1, 1);

	if (measure_core_three(&main_r, &eq_r, &pl_r, &cvr_r))
	{
		gint skin_w = (gint) rint((gdouble) cvr_r.width / scale);
		gint skin_h = (gint) rint((gdouble) cvr_r.height / scale);

		cfg.player_x = main_r.x;
		cfg.player_y = main_r.y;
		cfg.equalizer_x = eq_r.x;
		cfg.equalizer_y = eq_r.y;
		cfg.playlist_x = pl_r.x;
		cfg.playlist_y = pl_r.y;
		cvr_layout_place_cvr(cvr_r.x, cvr_r.y, skin_w, skin_h);
	}
	save_config();
}

static gboolean fresh_layout_tick(gpointer data)
{
	FreshLayoutJob *job = data;
	GdkRectangle main_r, eq_r, pl_r, cvr_r;
	CvrDefaultSeams seams;
	gint scale = MAX(cfg.doublesize + 1, 1);

	job->ticks++;
	job->since_apply++;
	if (!measure_core_three(&main_r, &eq_r, &pl_r, &cvr_r))
	{
		if (job->ticks < LAYOUT_MAX_TICKS)
			return G_SOURCE_CONTINUE;
		return G_SOURCE_REMOVE;
	}

	cvr_default_align_measured(&main_r, &eq_r, &pl_r, scale, &seams);
	if (!measured_seams_match(&main_r, &eq_r, &pl_r, &cvr_r, &seams))
	{
		job->stable_reads = 0;
		if (!job->applied_once ||
		    job->since_apply >= LAYOUT_REAPPLY_TICKS ||
		    job->ticks >= LAYOUT_MAX_TICKS)
		{
			apply_measured_alignment(&seams);
			job->applied_once = TRUE;
			job->since_apply = 0;
		}
		if (job->ticks >= LAYOUT_MAX_TICKS)
		{
			save_config();
			return G_SOURCE_REMOVE;
		}
		return G_SOURCE_CONTINUE;
	}

	job->stable_reads++;
	if (job->stable_reads >= LAYOUT_STABLE_NEEDED)
	{
		finish_fresh_layout();
		return G_SOURCE_REMOVE;
	}
	return G_SOURCE_CONTINUE;
}

void cvr_default_layout_schedule_startup(void)
{
	if (!xmms_first_run)
		return;
	memset(&layout_job, 0, sizeof(layout_job));
	g_timeout_add(LAYOUT_POLL_MS, fresh_layout_tick, &layout_job);
}
