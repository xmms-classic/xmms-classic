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
#include "dock.h"
#include "window_recovery_command.h"
#include "window_recovery_monitor.h"
#include <gdk/x11/gdkx.h>

#define RECOVERY_MONITOR_DEBOUNCE_MS 60

static gboolean monitor_installed;
static guint monitor_source_id;
static GList *watched_monitors;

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
			workarea.x, workarea.y, workarea.width,
			workarea.height
		};

		g_array_append_val(areas, rect);
	}
}

GArray *window_recovery_collect_workareas(void)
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

static gboolean monitor_tick(gpointer data)
{
	(void) data;
	monitor_source_id = 0;
	if (xmms_quitting || !mainwin)
		return G_SOURCE_REMOVE;
	if (window_recovery_refresh_live())
		save_config();
	return G_SOURCE_REMOVE;
}

static void schedule_recovery(void)
{
	if (xmms_quitting || !monitor_installed)
		return;
	dock_cancel_move();
	g_clear_handle_id(&monitor_source_id, g_source_remove);
	monitor_source_id = g_timeout_add(RECOVERY_MONITOR_DEBOUNCE_MS,
					  monitor_tick, NULL);
}

static void monitor_invalidate_cb(GdkMonitor *monitor, gpointer data)
{
	(void) monitor;
	(void) data;
	schedule_recovery();
}

static void detach_monitors(void)
{
	GList *node;

	for (node = watched_monitors; node; node = node->next)
	{
		GdkMonitor *monitor = node->data;

		g_signal_handlers_disconnect_by_func(
			monitor, G_CALLBACK(monitor_invalidate_cb), NULL);
		g_object_unref(monitor);
	}
	g_list_free(watched_monitors);
	watched_monitors = NULL;
}

static void attach_monitors(void)
{
	GdkDisplay *display = gdk_display_get_default();
	GListModel *model;
	guint n, i;

	detach_monitors();
	if (!display)
		return;
	model = gdk_display_get_monitors(display);
	n = model ? g_list_model_get_n_items(model) : 0;
	for (i = 0; i < n; i++)
	{
		GdkMonitor *monitor = g_list_model_get_item(model, i);
		GType type;

		if (!monitor)
			continue;
		type = G_TYPE_FROM_INSTANCE(monitor);
		if (g_signal_lookup("invalidate", type) != 0)
			g_signal_connect(monitor, "invalidate",
					 G_CALLBACK(monitor_invalidate_cb),
					 NULL);
		watched_monitors = g_list_append(watched_monitors, monitor);
	}
}

static void monitors_changed_cb(GListModel *model, guint position,
				guint removed, guint added, gpointer data)
{
	(void) model;
	(void) position;
	(void) removed;
	(void) added;
	(void) data;
	attach_monitors();
	schedule_recovery();
}

void window_recovery_cancel_pending(void)
{
	g_clear_handle_id(&monitor_source_id, g_source_remove);
}

void window_recovery_monitor_init(void)
{
	GdkDisplay *display = gdk_display_get_default();
	GListModel *model;

	if (monitor_installed || !display)
		return;
	model = gdk_display_get_monitors(display);
	if (!model)
		return;
	monitor_installed = TRUE;
	g_signal_connect(model, "items-changed",
			 G_CALLBACK(monitors_changed_cb), NULL);
	attach_monitors();
}
