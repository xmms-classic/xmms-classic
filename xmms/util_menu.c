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
static guint util_menu_leave_tag = 0;
static gboolean util_menu_pointer_inside = FALSE;

static void util_menu_cancel_leave(void)
{
	if (util_menu_leave_tag)
		g_source_remove(util_menu_leave_tag);
	util_menu_leave_tag = 0;
}

static gboolean util_menu_leave_close(gpointer data)
{
	GtkWidget *popover = data;

	util_menu_leave_tag = 0;
	if (util_menu_popover == popover && gtk_widget_get_mapped(popover))
		gtk_popover_popdown(GTK_POPOVER(popover));
	return G_SOURCE_REMOVE;
}

static void util_menu_pointer_enter(GtkEventControllerMotion *controller,
				    gdouble x, gdouble y, gpointer data)
{
	GtkWidget *popover = data;

	(void) controller;
	if (x < 0 || y < 0 || x >= gtk_widget_get_width(popover) ||
	    y >= gtk_widget_get_height(popover))
		return;
	util_menu_pointer_inside = TRUE;
	util_menu_cancel_leave();
}

static void util_menu_pointer_leave(GtkEventControllerMotion *controller,
				    gpointer data)
{
	GtkWidget *popover = data;

	(void) controller;
	if (!util_menu_pointer_inside)
		return;
	util_menu_pointer_inside = FALSE;
	util_menu_cancel_leave();
	util_menu_leave_tag = g_timeout_add(UTIL_MENU_LEAVE_DELAY_MS,
					    util_menu_leave_close, popover);
}

static void util_menu_connect_pointer(GtkWidget *popover)
{
	GtkEventController *motion = gtk_event_controller_motion_new();

	g_signal_connect(motion, "enter",
			 G_CALLBACK(util_menu_pointer_enter), popover);
	g_signal_connect(motion, "leave",
			 G_CALLBACK(util_menu_pointer_leave), popover);
	gtk_widget_add_controller(popover, motion);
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
		gint wx, wy;

		if (!gtk_widget_get_visible(window))
			continue;
		if (!fallback)
			fallback = window;
		widget_surface_root_origin(window, &wx, &wy);
		if (x_root >= (guint) MAX(wx, 0) && y_root >= (guint) MAX(wy, 0) &&
		    x_root < wx + gtk_widget_get_width(window) &&
		    y_root < wy + gtk_widget_get_height(window))
		{
			parent = window;
			break;
		}
	}
	g_list_free(windows);

	return parent ? parent : fallback;
}

static GtkWidget *util_menu_stack(GtkWidget *popover)
{
	GtkWidget *scroller = gtk_popover_get_child(GTK_POPOVER(popover));
	GtkWidget *stack;

	if (!scroller || !GTK_IS_SCROLLED_WINDOW(scroller))
		return NULL;
	stack = gtk_scrolled_window_get_child(GTK_SCROLLED_WINDOW(scroller));
	if (stack && GTK_IS_VIEWPORT(stack))
		stack = gtk_viewport_get_child(GTK_VIEWPORT(stack));
	return stack && GTK_IS_STACK(stack) ? stack : NULL;
}

static void util_menu_submenu_changed(GObject *object, GParamSpec *pspec,
				      gpointer data)
{
	GtkWidget *popover = data;
	GdkRectangle rect;

	(void) object;
	(void) pspec;
	if (!gtk_widget_get_visible(popover) ||
	    !gtk_popover_get_pointing_to(GTK_POPOVER(popover), &rect))
		return;
	/* Re-present the popup so a taller submenu gets the full height. */
	gtk_popover_set_pointing_to(GTK_POPOVER(popover), &rect);
}

static gboolean util_menu_show_cb(gpointer data)
{
	GtkWidget *popover = data;

	if (!gtk_widget_get_parent(popover))
		return G_SOURCE_REMOVE;
	gtk_popover_popup(GTK_POPOVER(popover));
	return G_SOURCE_REMOVE;
}

static void util_menu_connect_menu(GtkWidget *popover)
{
	GtkWidget *stack = util_menu_stack(popover);

	if (!stack)
		return;
	gtk_stack_set_visible_child_name(GTK_STACK(stack), "main");
	if (g_object_get_data(G_OBJECT(stack), "xmms-submenu-connected"))
		return;
	g_signal_connect_object(stack, "notify::visible-child-name",
				G_CALLBACK(util_menu_submenu_changed),
				popover, 0);
	g_object_set_data(G_OBJECT(stack), "xmms-submenu-connected",
			  GINT_TO_POINTER(1));
}

void util_menu_present(GtkWidget *parent, GtkWidget *popover,
		       guint x_root, guint y_root)
{
	GdkRectangle rect;
	gint wx, wy;

	widget_surface_root_origin(parent, &wx, &wy);
	rect.x = (gint) x_root - wx;
	rect.y = (gint) y_root - wy;
	rect.width = 1;
	rect.height = 1;
	gtk_popover_set_pointing_to(GTK_POPOVER(popover), &rect);
	/* GtkPopoverMenu finishes synchronising its separators at default
	 * priority; wait one idle turn so the popup sizes to the full menu. */
	util_menu_connect_menu(popover);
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

	util_menu_cancel_leave();
	util_menu_pointer_inside = FALSE;
	if (util_menu_popover)
	{
		g_object_remove_weak_pointer(G_OBJECT(util_menu_popover),
					     (gpointer *) &util_menu_popover);
		gtk_widget_unparent(util_menu_popover);
		util_menu_popover = NULL;
	}
	util_menu_popover = gtk_popover_menu_new_from_model(G_MENU_MODEL(menu));
	g_object_add_weak_pointer(G_OBJECT(util_menu_popover),
				  (gpointer *) &util_menu_popover);
	gtk_widget_set_parent(util_menu_popover, parent);
	gtk_popover_set_has_arrow(GTK_POPOVER(util_menu_popover), FALSE);
	util_menu_connect_pointer(util_menu_popover);
	util_menu_present(parent, util_menu_popover, x_root, y_root);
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
