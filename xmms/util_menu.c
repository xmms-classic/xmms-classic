/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2001  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2006  Haavard Kvaalen <havardk@xmms.org>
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
#include "libxmms/trace_input.h"
#include "util_menu.h"

#include <gdk/x11/gdkx.h>
#include <X11/Xlib.h>

#include "widget.h"

void util_move_popup_window(GtkWidget *window, gint x, gint y)
{
	GdkSurface *surface = gtk_native_get_surface(GTK_NATIVE(window));

	if (!surface)
		return;
	XMoveWindow(GDK_DISPLAY_XDISPLAY(gdk_display_get_default()),
		    GDK_SURFACE_XID(surface), x, y);
}

void util_show_popup_window_at(GtkWidget *window, gint x, gint y)
{
	gtk_widget_show(window);
	util_move_popup_window(window, x, y);
}

static GtkWidget *util_menu_popover = NULL;
static gchar *util_menu_action_prefix = NULL;
static GActionGroup *util_menu_action_group = NULL;

static gboolean util_menu_cancel_event(GtkEventControllerLegacy *controller,
				       GdkEvent *event, gpointer data)
{
	GtkWidget *root = data;
	GdkEventType type = gdk_event_get_event_type(event);

	(void) controller;
	if ((type == GDK_KEY_PRESS &&
	     gdk_key_event_get_keyval(event) == GDK_KEY_Escape) ||
	    (type == GDK_BUTTON_PRESS &&
	     gdk_button_event_get_button(event) == GDK_BUTTON_SECONDARY))
	{
		if (GTK_IS_WINDOW(root))
			gtk_window_close(GTK_WINDOW(root));
		else
			gtk_popover_popdown(GTK_POPOVER(root));
		return TRUE;
	}
	return FALSE;
}

GtkEventController *util_menu_install_dismissal(GtkWidget *widget,
					       GtkWidget *root)
{
	GtkEventController *events = gtk_event_controller_legacy_new();

	gtk_event_controller_set_propagation_phase(events, GTK_PHASE_CAPTURE);
	g_signal_connect(events, "event", G_CALLBACK(util_menu_cancel_event), root);
	gtk_widget_add_controller(widget, events);
	return events;
}

void util_menu_set_action_group(const gchar * prefix, GActionGroup * group)
{
	g_free(util_menu_action_prefix);
	util_menu_action_prefix = g_strdup(prefix);
	g_clear_object(&util_menu_action_group);
	if (group)
		util_menu_action_group = g_object_ref(group);
}

static GtkWidget *util_menu_popup_parent(guint x_root, guint y_root)
{
	GList *windows, *node;
	GtkWidget *parent = NULL, *fallback = NULL;

	windows = gtk_window_list_toplevels();
	for (node = windows; node; node = node->next)
	{
		GtkWidget *window = node->data;
		gint wx, wy, scale;

		if (!gtk_widget_get_visible(window))
			continue;
		if (!fallback)
			fallback = window;
		scale = widget_surface_scale_factor(window);
		widget_surface_root_origin(window, &wx, &wy);
		if (x_root >= (guint) MAX(wx, 0) && y_root >= (guint) MAX(wy, 0) &&
		    x_root < wx + gtk_widget_get_width(window) * scale &&
		    y_root < wy + gtk_widget_get_height(window) * scale)
		{
			parent = window;
			break;
		}
	}
	g_list_free(windows);

	return parent ? parent : fallback;
}

static gboolean util_menu_show_cb(gpointer data)
{
	XMMS_TRACE_CALLBACK("menu.show");
	GtkWidget *popover = data;
	gint64 *queued = g_object_get_data(G_OBJECT(popover), "menu-queued");

	if (queued)
		xmms_trace_stage_waited("menu.queue", *queued);

	if (!gtk_widget_get_parent(popover))
		return G_SOURCE_REMOVE;
	gtk_popover_popup(GTK_POPOVER(popover));
	return G_SOURCE_REMOVE;
}

void util_menu_present(GtkWidget *parent, GtkWidget *popover,
		       guint x_root, guint y_root)
{
	GdkRectangle rect;
	gdouble local_x, local_y;

	widget_root_to_local(parent, x_root, y_root, &local_x, &local_y);
	rect.x = (gint) local_x;
	rect.y = (gint) local_y;
	rect.width = 1;
	rect.height = 1;
	gtk_popover_set_pointing_to(GTK_POPOVER(popover), &rect);
	if (xmms_trace_enabled())
	{
		gint64 *queued = g_new(gint64, 1);

		xmms_trace_popup(popover, "menu");
		g_object_set_data_full(G_OBJECT(popover), "menu-queued", queued, g_free);
		*queued = g_get_monotonic_time();
	}
	g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, util_menu_show_cb,
			g_object_ref(popover), g_object_unref);
}

void util_menu_popup(GMenu *menu, guint x_root, guint y_root)
{
	GtkWidget *parent;

	if (!menu)
		return;
	parent = util_menu_popup_parent(x_root, y_root);
	if (!parent)
		return;
	if (util_menu_action_prefix && util_menu_action_group)
		gtk_widget_insert_action_group(parent, util_menu_action_prefix,
					       util_menu_action_group);

	if (util_menu_popover)
		g_object_remove_weak_pointer(G_OBJECT(util_menu_popover),
					     (gpointer *) &util_menu_popover);
	util_menu_popup_flyout(&util_menu_popover, G_MENU_MODEL(menu), parent,
			       util_menu_action_group, x_root, y_root);
	g_object_add_weak_pointer(G_OBJECT(util_menu_popover),
				  (gpointer *) &util_menu_popover);
}

#ifdef ENABLE_NLS
char* util_menu_translate(const char *path, void *func_data)
{
	char *translation = gettext(path);

	if (!translation || *translation != '/')
	{
		g_warning("Bad translation for menupath: %s", path);
		translation = (char*) path;
	}

	return translation;
}
#endif
