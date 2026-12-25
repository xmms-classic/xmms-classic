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
#include "dock.h"
#include "general.h"
#include "plugin.h"
#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"

#include <gdk/gdk.h>
#include <gdk/x11/gdkx.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <string.h>

#define UPGRADE_TICK_MS 30
#define UPGRADE_MAX_ATTEMPTS 200
#define UPGRADE_STABLE_READS 3

typedef GtkWidget *(*CvrGetWindowFunc)(void);
typedef void (*CvrApplySizeFunc)(gint, gint);
typedef void (*CvrApplyGeomFunc)(gint, gint, gint, gint);

typedef struct
{
	GeneralPlugin *plugin;
	CvrGetWindowFunc get_window;
	CvrApplySizeFunc apply_size;
	CvrApplyGeomFunc apply_geometry;
	gboolean saved_fullscreen;
	gboolean size_requested;
	gint attempts;
	gint core_stable_reads;
	gint cvr_stable_reads;
	CvrUpgradeRect prev_main;
	CvrUpgradeRect prev_eq;
	CvrUpgradeRect prev_pl;
	gint prev_cvr_w, prev_cvr_h;
} CvrUpgradeTask;

static GeneralPlugin *find_cvr_general_plugin(void)
{
	GList *node;

	for (node = get_general_list(); node; node = node->next)
	{
		GeneralPlugin *gp = node->data;

		if (gp && gp->filename && gp->handle &&
		    strcmp(g_basename(gp->filename),
			   CVR_DEFAULT_PLUGIN_BASENAME) == 0)
			return gp;
	}
	return NULL;
}

static gboolean resolve_cvr_helpers(GeneralPlugin *gp, CvrGetWindowFunc *get_win,
				    CvrApplySizeFunc *apply_size,
				    CvrApplyGeomFunc *apply_geom)
{
	*get_win = NULL;
	*apply_size = NULL;
	*apply_geom = NULL;
	if (!gp || !gp->handle)
		return FALSE;
	g_module_symbol(gp->handle, "cvr_plugin_get_window",
			(gpointer *) get_win);
	g_module_symbol(gp->handle, "cvr_plugin_apply_window_size",
			(gpointer *) apply_size);
	g_module_symbol(gp->handle, "cvr_plugin_apply_window_geometry",
			(gpointer *) apply_geom);
	return *get_win && *apply_size && *apply_geom;
}

static gboolean read_saved_fullscreen(void)
{
	gchar *filename = xmms_user_path("config");
	ConfigFile *cfgfile = xmms_cfg_open_file(filename);
	gboolean fullscreen = FALSE;

	if (cfgfile)
	{
		xmms_cfg_read_boolean(cfgfile, CVR_DEFAULT_SECTION, "fullscreen",
				      &fullscreen);
		xmms_cfg_free(cfgfile);
	}
	g_free(filename);
	return fullscreen;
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

static gboolean read_root_cardinals(Display *dpy, Window root, const char *name,
				    unsigned long **values,
				    unsigned long *count)
{
	Atom prop_name = XInternAtom(dpy, name, False);
	Atom actual_type = None;
	int actual_format = 0;
	unsigned long nitems = 0, bytes_after = 0;
	unsigned char *data = NULL;
	gboolean ok = FALSE;

	if (!prop_name)
		return FALSE;
	if (XGetWindowProperty(dpy, root, prop_name, 0, 1024, False,
			       XA_CARDINAL, &actual_type, &actual_format,
			       &nitems, &bytes_after, &data) != Success)
		return FALSE;
	if (data && actual_type == XA_CARDINAL && actual_format == 32 &&
	    nitems > 0)
	{
		*values = (unsigned long *) data;
		*count = nitems;
		ok = TRUE;
	}
	else if (data)
	{
		XFree(data);
	}
	return ok;
}

static CvrUpgradeRect monitor_workarea_for_main(const CvrUpgradeRect *main_rect)
{
	GtkWidget *mw = mainwin;
	GdkSurface *surface = mw && gtk_native_get_surface(GTK_NATIVE(mw)) ?
		gtk_native_get_surface(GTK_NATIVE(mw)) : NULL;
	GdkDisplay *display = surface ? gdk_surface_get_display(surface) :
		gdk_display_get_default();
	CvrUpgradeRect *monitors = NULL, net_wa = { 0, 0, 0, 0 }, wa;
	gboolean has_net_wa = FALSE;
	gint i, n = 0;

	if (display)
	{
		GListModel *model = gdk_display_get_monitors(display);

		n = model ? (gint) g_list_model_get_n_items(model) : 0;
		monitors = g_new0(CvrUpgradeRect, MAX(n, 1));
		for (i = 0; i < n; i++)
		{
			GdkMonitor *m = g_list_model_get_item(model, i);
			GdkRectangle g;

			if (!m)
				continue;
			gdk_monitor_get_geometry(m, &g);
			g_object_unref(m);
			monitors[i] = (CvrUpgradeRect) { g.x, g.y, g.width, g.height };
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
			n = 1;
		}

		if (GDK_IS_X11_DISPLAY(display))
		{
			Display *dpy = GDK_DISPLAY_XDISPLAY(display);
			Window root = gdk_x11_display_get_xrootwindow(display);
			unsigned long *current = NULL, *workareas = NULL;
			unsigned long cur_n = 0, wa_n = 0, desktop = 0;

			if (read_root_cardinals(dpy, root, "_NET_CURRENT_DESKTOP",
						&current, &cur_n))
			{
				desktop = current[0];
				XFree(current);
			}
			if (read_root_cardinals(dpy, root, "_NET_WORKAREA",
						&workareas, &wa_n))
			{
				if (wa_n >= (desktop + 1) * 4)
				{
					unsigned long *p = &workareas[desktop * 4];

					net_wa = (CvrUpgradeRect) { (gint) p[0], (gint) p[1],
								    (gint) p[2], (gint) p[3] };
					has_net_wa = net_wa.width > 0 && net_wa.height > 0;
				}
				XFree(workareas);
			}
		}
	}

	wa = cvr_upgrade_monitor_workarea(monitors, n, main_rect,
					  &net_wa, has_net_wa);
	g_free(monitors);
	return wa;
}

static CvrUpgradeTask upgrade_task;

static gboolean upgrade_placement_tick(gpointer data)
{
	CvrUpgradeTask *task = data;
	CvrUpgradeGeometryInput in;
	CvrUpgradePlacement place;
	CvrUpgradeRect main_r, eq_r, pl_r, cvr_r, wa;
	GtkWidget *cvr_win;
	gboolean main_vis, eq_vis, pl_vis;

	task->attempts++;
	if (task->attempts > UPGRADE_MAX_ATTEMPTS || task->saved_fullscreen)
		return G_SOURCE_REMOVE;
	if (!task->plugin || !g_list_find(get_general_enabled_list(), task->plugin))
		return G_SOURCE_REMOVE;

	cvr_win = task->get_window();
	main_vis = mainwin && gtk_widget_get_mapped(mainwin);
	eq_vis = equalizerwin && gtk_widget_get_mapped(equalizerwin);
	pl_vis = playlistwin && gtk_widget_get_mapped(playlistwin);

	if (!cvr_win || !gtk_widget_get_mapped(cvr_win) || !main_vis ||
	    (cfg.equalizer_visible && !eq_vis) ||
	    (cfg.playlist_visible && !pl_vis))
	{
		return G_SOURCE_CONTINUE;
	}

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
		task->apply_size(CVR_UPGRADE_SKIN_WIDTH, CVR_UPGRADE_SKIN_HEIGHT);
		task->size_requested = TRUE;
		task->cvr_stable_reads = 0;
		task->prev_cvr_w = cvr_r.width;
		task->prev_cvr_h = cvr_r.height;
		return G_SOURCE_CONTINUE;
	}

	if (cvr_r.width == task->prev_cvr_w && cvr_r.height == task->prev_cvr_h &&
	    cvr_r.width > 0 && cvr_r.height > 0)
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
	in.cvr_width = cvr_r.width > 0 ? cvr_r.width : CVR_UPGRADE_SKIN_WIDTH;
	in.cvr_height = cvr_r.height > 0 ? cvr_r.height : CVR_UPGRADE_SKIN_HEIGHT;
	in.fullscreen = task->saved_fullscreen;

	place = cvr_upgrade_choose_placement(&in);
	if (place.place)
	{
		task->apply_geometry(place.rect.x, place.rect.y,
				     CVR_UPGRADE_SKIN_WIDTH,
				     CVR_UPGRADE_SKIN_HEIGHT);
		gdk_display_flush(gdk_display_get_default());
		save_config();
	}

	return G_SOURCE_REMOVE;
}

void cvr_upgrade_schedule_placement(void)
{
	GeneralPlugin *gp;

	if (!cvr_default_auto_enabled())
		return;
	gp = find_cvr_general_plugin();
	if (!gp)
		return;

	memset(&upgrade_task, 0, sizeof (upgrade_task));
	upgrade_task.plugin = gp;
	if (!resolve_cvr_helpers(gp, &upgrade_task.get_window,
				 &upgrade_task.apply_size,
				 &upgrade_task.apply_geometry))
		return;
	upgrade_task.saved_fullscreen = read_saved_fullscreen();
	g_timeout_add(UPGRADE_TICK_MS, upgrade_placement_tick, &upgrade_task);
}
