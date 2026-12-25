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
#include "cvr_ui.h"

static void popover_closed(GtkPopover *popover, gpointer data)
{
	(void) data;
	gtk_widget_unparent(GTK_WIDGET(popover));
}

void cvr_menu_popup(CvrState *st, gdouble x, gdouble y)
{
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
	gtk_popover_popup(GTK_POPOVER(popover));
}
