/*
 * CoverViewerXP plugin for XMMS Classic
 * Copyright (C) 2026 XMMS Classic contributors
 * Based on XMMS CoverViewerXP by Eric "Caligari" Villani (2003-2004)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "libxmms/trace_input.h"
#include "cvr_ui.h"

static gboolean unparent_popover_cb(gpointer data)
{
	GtkWidget *popover = data;

	if (gtk_widget_get_parent(popover))
		gtk_widget_unparent(popover);
	return G_SOURCE_REMOVE;
}

static void popover_closed(GtkPopover *popover, gpointer data)
{
	(void) data;
	/* GtkModelButton pops the menu down before activating its action, and
	 * closed runs inside popdown; unparenting now would cut action lookup. */
	g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, unparent_popover_cb,
			g_object_ref(popover), g_object_unref);
}

static gboolean represent_popover_cb(gpointer data)
{
	GtkWidget *popover = data;

	if (gtk_widget_get_parent(popover) && gtk_widget_get_visible(popover))
	{
		gtk_widget_queue_resize(popover);
		gtk_popover_present(GTK_POPOVER(popover));
	}
	return G_SOURCE_REMOVE;
}

void cvr_menu_popup(CvrState *st, gdouble x, gdouble y)
{
	XMMS_TRACE_CALLBACK("cover.menu");
	GtkWidget *popover;
	GMenu *menu;
	GSimpleActionGroup *group;
	GdkRectangle rect;

	if (!st->area)
		return;
	menu = g_menu_new();
	group = g_simple_action_group_new();
	cvr_menu_build_model(menu, group, st);
	gtk_widget_insert_action_group(st->area, "menu",
				       G_ACTION_GROUP(group));
	g_object_unref(group);

	popover = gtk_popover_menu_new_from_model(G_MENU_MODEL(menu));
	g_object_unref(menu);
	gtk_popover_set_has_arrow(GTK_POPOVER(popover), FALSE);
	rect.x = (gint) x;
	rect.y = (gint) y;
	rect.width = 1;
	rect.height = 1;
	gtk_popover_set_pointing_to(GTK_POPOVER(popover), &rect);
	gtk_widget_set_parent(popover, st->area);
	g_signal_connect(popover, "closed", G_CALLBACK(popover_closed), NULL);
	xmms_trace_popup(popover, "cover-menu");
	gtk_popover_popup(GTK_POPOVER(popover));
	/* First placement measures before row layout settles and clips row four. */
	g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, represent_popover_cb,
			g_object_ref(popover), g_object_unref);
}
