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

void mainwin_show(gboolean show)
{
	mainwin_menu_set_checked("gen-show-main", show);
	skinnedwin_show(main_sw, show);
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

	mainwin_menu_sync("opt-shuffle", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_SHUFFLE, cfg.shuffle);
	mainwin_menu_sync("opt-repeat", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_REPEAT, cfg.repeat);
	mainwin_menu_sync("opt-easy-move", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_EASY_MOVE, cfg.easy_move);
	mainwin_menu_sync("opt-npa", MAINWIN_MENU_OPTIONS, MAINWIN_OPT_NPA,
			  cfg.no_playlist_advance);
	mainwin_menu_sync_radio("opt-timer", MAINWIN_MENU_OPTIONS,
				cfg.timer_mode == TIMER_ELAPSED ?
				MAINWIN_OPT_TELAPSED : MAINWIN_OPT_TREMAINING);
	mainwin_menu_sync("opt-timer-display", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_TDISPLAY, cfg.timer_minutes_only);
	mainwin_menu_sync("opt-always-on-top", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_ALWAYS, cfg.always_on_top);
	mainwin_menu_sync("opt-sticky", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_STICKY, cfg.sticky);
	mainwin_menu_sync("opt-double-size", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_DOUBLESIZE, cfg.doublesize);
	mainwin_menu_sync("opt-main-shade", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_WS, cfg.player_shaded);
	mainwin_menu_sync("opt-playlist-shade", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_PWS, cfg.playlist_shaded);
	mainwin_menu_sync("opt-eq-shade", MAINWIN_MENU_OPTIONS,
			  MAINWIN_OPT_EQWS, cfg.equalizer_shaded);

	mainwin_menu_sync("song-autoscroll", MAINWIN_MENU_SONGNAME,
			  MAINWIN_SONGNAME_SCROLL, cfg.autoscroll);

	mainwin_menu_sync_radio("vis-mode", MAINWIN_MENU_VIS, cfg.vis_type);
	mainwin_menu_sync_radio("vis-analyzer-mode", MAINWIN_MENU_VIS,
				MAINWIN_VIS_ANALYZER_NORMAL + cfg.analyzer_mode);
	mainwin_menu_sync_radio("vis-analyzer-type", MAINWIN_MENU_VIS,
				MAINWIN_VIS_ANALYZER_LINES + cfg.analyzer_type);
	mainwin_menu_sync("vis-analyzer-peaks", MAINWIN_MENU_VIS,
			  MAINWIN_VIS_ANALYZER_PEAKS, cfg.analyzer_peaks);
	mainwin_menu_sync_radio("vis-scope-mode", MAINWIN_MENU_VIS,
				MAINWIN_VIS_SCOPE_DOT + cfg.scope_mode);
	mainwin_menu_sync_radio("vis-vu-mode", MAINWIN_MENU_VIS,
				MAINWIN_VIS_VU_NORMAL + cfg.vu_mode);
	mainwin_menu_sync_radio("vis-refresh", MAINWIN_MENU_VIS,
				MAINWIN_VIS_REFRESH_FULL + cfg.vis_refresh);
	mainwin_menu_sync_radio("vis-afalloff", MAINWIN_MENU_VIS,
				MAINWIN_VIS_AFALLOFF_SLOWEST + cfg.analyzer_falloff);
	mainwin_menu_sync_radio("vis-pfalloff", MAINWIN_MENU_VIS,
				MAINWIN_VIS_PFALLOFF_SLOWEST + cfg.peaks_falloff);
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
	mainwin_install_accelerators();
	g_signal_connect(window, "destroy", G_CALLBACK(mainwin_destroy),
			 NULL);
	widget_connect_click(window, mainwin_press, mainwin_release, NULL);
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
	.pos_x = &cfg.player_x,
	.pos_y = &cfg.player_y,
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
