/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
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

SkinnedWindow *main_sw;
static GtkWidget *mainwin_area = NULL;

GtkWidget *mainwin_area_widget(void)
{
	return mainwin_area;
}

static void panel_active(GtkWindow *panel, GParamSpec *spec, gpointer data)
{
	(void) spec;
	(void) data;
	if (gtk_window_is_active(panel) && main_sw && mainwin &&
	    gtk_window_get_transient_for(panel) == GTK_WINDOW(mainwin) &&
	    gtk_widget_get_mapped(mainwin))
		skinnedwin_raise(main_sw);
}

static void sync_panel_parent(GtkWidget *panel)
{
	GtkWindow *parent = NULL;

	if (mainwin && cfg.player_visible && gtk_widget_get_mapped(mainwin))
		parent = GTK_WINDOW(mainwin);
	if (gtk_window_get_transient_for(GTK_WINDOW(panel)) != parent)
		gtk_window_set_transient_for(GTK_WINDOW(panel), parent);
}

/* Plugins can start before the player maps and outlive a replacement shell. */
static void sync_panels(GtkWidget *window, gpointer data)
{
	GList *node;

	(void) window;
	(void) data;
	for (node = dock_window_list; node; node = node->next)
		if (g_object_get_data(node->data, "xmms-player-panel"))
			sync_panel_parent(node->data);
}

void mainwin_register_panel(GtkWidget *panel)
{
	dock_window_list = dock_add_window(dock_window_list, panel);
	g_object_set_data(G_OBJECT(panel), "xmms-player-panel", GINT_TO_POINTER(1));
	g_signal_connect(panel, "notify::is-active", G_CALLBACK(panel_active), NULL);
	mainwin_install_accelerators(panel);
	sync_panel_parent(panel);
}

void mainwin_unregister_panel(GtkWidget *panel)
{
	g_signal_handlers_disconnect_by_func(panel, panel_active, NULL);
	g_object_set_data(G_OBJECT(panel), "xmms-player-panel", NULL);
	dock_window_list = dock_remove_window(dock_window_list, panel);
}

void mainwin_show(gboolean show)
{
	mainwin_menu_set_checked("gen-show-main", show);
	skinnedwin_show(main_sw, show);
	if (show)
		sync_panels(mainwin, NULL);
}

static void player_before_show(SkinnedWindow * sw)
{
	(void) sw;

	if (cfg.player_shaded)
		vis_clear_data(active_vis);
	mainwin_vis_set_active_vis(MAINWIN_VIS_ACTIVE_MAINWIN);
}

static void player_before_hide(SkinnedWindow * sw)
{
	(void) sw;

	if (cfg.player_shaded)
	{
		svis_clear_data(mainwin_svis);
		vis_clear_data(playlistwin_vis);
	}
}

static void player_hidden(SkinnedWindow * sw)
{
	(void) sw;

	mainwin_vis_set_active_vis(MAINWIN_VIS_ACTIVE_PLAYLISTWIN);
}

void create_popups(void)
{
	mainwin_build_menus();

	playlist_set_shuffle(cfg.shuffle);
	tbutton_set_toggled(mainwin_shuffle, cfg.shuffle);
	tbutton_set_toggled(mainwin_repeat, cfg.repeat);
	hint_set_always(cfg.always_on_top);
	hint_set_sticky(cfg.sticky);
}

static void mainwin_create_widgets(void)
{
	mainwin_view_create_titlebar();
	mainwin_controls_create_transport();
	mainwin_controls_create_shaded_transport();
	mainwin_controls_create_toggles();
	mainwin_view_create_display();
	mainwin_menu_create_row();
	mainwin_controls_create_sliders();
	mainwin_view_create_body();
	mainwin_controls_create_progress();
	mainwin_view_create_shaded_timer();
	mainwin_view_init_shade();
}

static gint player_skin_width(void)
{
	return 275;
}

static gint player_skin_height(void)
{
	return 116;
}

static gint player_scale(void)
{
	return cfg.doublesize + 1;
}

static void player_connect_events(SkinnedWindow * sw, GtkWidget * window,
				  GtkWidget * area)
{
	(void) sw;

	mainwin = window;
	mainwin_area = area;

	mainwin_set_icon(window);
	mainwin_install_accelerators(window);
	g_signal_connect_after(window, "map", G_CALLBACK(sync_panels), NULL);
	g_signal_connect_after(window, "unmap", G_CALLBACK(sync_panels), NULL);
	g_signal_connect(window, "destroy", G_CALLBACK(mainwin_destroy),
			 NULL);
	widget_connect_click_full(window, mainwin_press, mainwin_release,
				  dock_move_cancel, NULL);
	widget_connect_motion(window, mainwin_motion, NULL);
	widget_connect_scroll(window, mainwin_scroll_event, NULL);
	widget_connect_key(window, mainwin_keypress, NULL);
	widget_connect_focus(window, mainwin_focus_in, mainwin_focus_out, NULL);
	xmms_drop_dest_set(window, G_CALLBACK(mainwin_drop));
	skinnedwin_xevent_init();
}

static const SkinnedWindowSpec player_spec = {
	.title = "XMMS",
	.xclass = "XMMS_Player",
	.role = SKINNED_ROLE_PLAYER,
	.resizable = FALSE,
	.mask = SKINNED_MASK_MAIN,
	.shade_height = 14,
	.skin_width = player_skin_width,
	.skin_height = player_skin_height,
	.scale = player_scale,
	.shaded = &cfg.player_shaded,
	.visible = &cfg.player_visible,
	.pos_x = &cfg.player_display_x,
	.pos_y = &cfg.player_display_y,
	.surface = &mainwin_bg,
	.widgets = &mainwin_wlist,
	.paint_bg = player_paint_bg,
	.apply_shade = player_apply_shade,
	.before_show = player_before_show,
	.before_hide = player_before_hide,
	.hidden = player_hidden,
	.connect_events = player_connect_events
};

void mainwin_create(void)
{
	main_sw = skinnedwin_create(&player_spec);
	mainwin_create_widgets();
}

void mainwin_recreate(void)
{
	g_signal_handlers_disconnect_by_func(mainwin, mainwin_destroy, NULL);
	skinnedwin_recreate(main_sw);
}
