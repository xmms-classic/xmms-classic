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

#include "libxmms/xmmsctrl.h"

typedef enum
{
	ACT_PLAY_PAUSE,
	ACT_STOP,
	ACT_PREV,
	ACT_NEXT,
	ACT_SLIDESHOW,
	ACT_RATIO,
	ACT_SKIN,
	ACT_BUTTONS,
	ACT_INDEX,
	ACT_TITLE,
	ACT_FULLSCREEN,
	ACT_AUTOHIDE,
	ACT_MANAGE,
	ACT_EDIT_LYRICS,
	ACT_SHOW_XMMS,
	ACT_CLOSE
} MenuActionKind;

typedef struct
{
	CvrState *st;
	MenuActionKind kind;
} MenuAction;

static void run_action(CvrState *st, MenuActionKind kind)
{
	switch (kind)
	{
	case ACT_PLAY_PAUSE:
		if (st->session >= 0)
			xmms_remote_play_pause(st->session);
		break;
	case ACT_STOP:
		cvr_transport_stop(st);
		break;
	case ACT_PREV:
		cvr_transport_prev(st);
		break;
	case ACT_NEXT:
		cvr_transport_next(st);
		break;
	case ACT_SLIDESHOW:
		st->cfg.slideshow = !st->cfg.slideshow;
		cvr_window_save_config(st);
		cvr_window_redraw(st);
		break;
	case ACT_RATIO:
		st->cfg.preserve_ratio = !st->cfg.preserve_ratio;
		cvr_window_reload_cover(st);
		cvr_window_save_config(st);
		break;
	case ACT_SKIN:
		st->cfg.skinned = !st->cfg.skinned;
		cvr_window_save_config(st);
		cvr_window_redraw(st);
		break;
	case ACT_BUTTONS:
		st->cfg.show_buttons = !st->cfg.show_buttons;
		cvr_window_save_config(st);
		cvr_window_redraw(st);
		break;
	case ACT_INDEX:
		st->cfg.show_index = !st->cfg.show_index;
		cvr_window_save_config(st);
		cvr_window_redraw(st);
		break;
	case ACT_TITLE:
		st->cfg.show_title = !st->cfg.show_title;
		cvr_window_save_config(st);
		cvr_window_redraw(st);
		break;
	case ACT_FULLSCREEN:
		cvr_window_toggle_fullscreen(st);
		break;
	case ACT_AUTOHIDE:
		st->cfg.auto_hide = !st->cfg.auto_hide;
		cvr_window_reload_cover(st);
		cvr_window_save_config(st);
		break;
	case ACT_MANAGE:
		cvr_manager_show(st);
		break;
	case ACT_EDIT_LYRICS:
		cvr_editor_show(st);
		break;
	case ACT_SHOW_XMMS:
		if (st->session >= 0)
			cvr_transport_show_xmms(st,
				!xmms_remote_is_main_win(st->session));
		break;
	case ACT_CLOSE:
		if (st->window)
			gtk_widget_set_visible(st->window, FALSE);
		break;
	}
}

static void menu_button_cb(GtkButton *button, gpointer data)
{
	MenuAction *action = data;
	CvrState *st = action->st;
	MenuActionKind kind = action->kind;
	GtkWidget *widget = GTK_WIDGET(button);
	GtkWidget *ancestor = gtk_widget_get_ancestor(widget, GTK_TYPE_POPOVER);

	run_action(st, kind);
	if (ancestor)
		gtk_popover_popdown(GTK_POPOVER(ancestor));
}

static void add_item(GtkWidget *box, CvrState *st, const gchar *label,
		     MenuActionKind kind)
{
	GtkWidget *button = gtk_button_new_with_label(label);
	MenuAction *action = g_new0(MenuAction, 1);

	action->st = st;
	action->kind = kind;
	g_object_set_data_full(G_OBJECT(button), "cvr-menu-action",
			       action, g_free);
	gtk_widget_add_css_class(button, "flat");
	g_signal_connect(button, "clicked", G_CALLBACK(menu_button_cb),
			 action);
	gtk_box_append(GTK_BOX(box), button);
}

static void add_separator(GtkWidget *box)
{
	gtk_box_append(GTK_BOX(box),
		       gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
}

static void popover_closed(GtkPopover *popover, gpointer data)
{
	(void) data;
	gtk_widget_unparent(GTK_WIDGET(popover));
}

void cvr_menu_popup(CvrState *st, gdouble x_root, gdouble y_root)
{
	GtkWidget *popover;
	GtkWidget *box;
	gboolean xmms_visible = FALSE;

	(void) x_root;
	(void) y_root;
	if (!st->area)
		return;
	popover = gtk_popover_new();
	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_widget_set_margin_start(box, 6);
	gtk_widget_set_margin_end(box, 6);
	gtk_widget_set_margin_top(box, 6);
	gtk_widget_set_margin_bottom(box, 6);
	gtk_popover_set_child(GTK_POPOVER(popover), box);
	gtk_popover_set_has_arrow(GTK_POPOVER(popover), FALSE);
	gtk_widget_set_parent(popover, st->area);
	g_signal_connect(popover, "closed", G_CALLBACK(popover_closed), NULL);

	add_item(box, st, "Play / Pause", ACT_PLAY_PAUSE);
	add_item(box, st, "Stop", ACT_STOP);
	add_item(box, st, "Previous track", ACT_PREV);
	add_item(box, st, "Next track", ACT_NEXT);
	add_separator(box);
	add_item(box, st, st->cfg.slideshow ? "Disable slideshow" :
		  "Enable slideshow", ACT_SLIDESHOW);
	add_item(box, st, st->cfg.preserve_ratio ? "Do not preserve ratio" :
		  "Preserve ratio", ACT_RATIO);
	add_item(box, st, st->cfg.skinned ? "Disable skin" : "Enable skin",
		 ACT_SKIN);
	add_item(box, st, st->cfg.show_buttons ? "Hide buttons" :
		  "Show buttons", ACT_BUTTONS);
	add_item(box, st, st->cfg.show_index ? "Hide picture index" :
		  "Show picture index", ACT_INDEX);
	add_item(box, st, st->cfg.show_title ? "Hide title" : "Show title",
		 ACT_TITLE);
	add_item(box, st, st->cfg.fullscreen ? "Windowed" : "Fullscreen",
		 ACT_FULLSCREEN);
	add_item(box, st, st->cfg.auto_hide ? "Disable auto-hide" :
		  "Enable auto-hide", ACT_AUTOHIDE);
	add_separator(box);
	add_item(box, st, "Manage covers...", ACT_MANAGE);
	add_item(box, st, "Edit lyrics...", ACT_EDIT_LYRICS);
	if (st->session >= 0)
		xmms_visible = xmms_remote_is_main_win(st->session);
	add_item(box, st, xmms_visible ? "Minimize XMMS" : "Show XMMS",
		 ACT_SHOW_XMMS);
	add_item(box, st, "Hide CoverViewerXP", ACT_CLOSE);
	gtk_widget_set_visible(box, TRUE);
	gtk_popover_popup(GTK_POPOVER(popover));
}
