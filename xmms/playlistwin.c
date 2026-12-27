/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2002  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2006  Haavard Kvaalen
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
#include "xmms.h"
#include "mainwin_menu.h"
#include "playlistwin_internal.h"
#include "libxmms/dirbrowser.h"
#include "libxmms/util.h"
#include <X11/Xutil.h>

GtkWidget *playlistwin;
SkinnedWindow *playlist_sw;
GtkWidget *playlistwin_sort_popover, *playlistwin_sub_popover;
GtkWidget *playlistwin_popup_popover;
gint playlistwin_popup_pos;

cairo_surface_t *playlistwin_bg;
GtkWidget *playlistwin_area = NULL;

gboolean playlistwin_focus = FALSE;

PlayList_List *playlistwin_list = NULL;
PButton *playlistwin_shade, *playlistwin_close;
PlaylistSlider *playlistwin_slider = NULL;
TextBox *playlistwin_time_min, *playlistwin_time_sec;
TextBox *playlistwin_info, *playlistwin_sinfo;
SButton *playlistwin_srew, *playlistwin_splay;
SButton *playlistwin_spause, *playlistwin_sstop;
SButton *playlistwin_sfwd, *playlistwin_seject;
SButton *playlistwin_sscroll_up, *playlistwin_sscroll_down;
Vis *playlistwin_vis;

GList *playlistwin_wlist = NULL;

extern TButton *mainwin_pl;

static void playlistwin_set_hints(void);

gboolean playlistwin_item_visible(int index)
{
	if (index >= playlistwin_list->pl_first &&
	    index < (playlistwin_list->pl_first + playlistwin_list->pl_num_visible))
		return TRUE;
	return FALSE;
}

int playlistwin_get_toprow(void)
{
	if (playlistwin_list)
		return (playlistwin_list->pl_first);
	return (-1);
}

void playlistwin_set_toprow(int toprow)
{
	if (playlistwin_list)
		playlistwin_list->pl_first = toprow;
	playlistwin_update_list();
}

void playlistwin_update_list(void)
{
	g_return_if_fail(playlistwin_list != NULL);

	playlist_notify_set_viewport(playlistwin_list->pl_first,
				     playlistwin_list->pl_num_visible);
	draw_widget(playlistwin_list);
	draw_widget(playlistwin_slider);
	playlistwin_update_info();
	playlistwin_update_sinfo();
}

void playlistwin_check_pos_current(int pos)
{
	int row, bottom;

	if (!playlistwin_list)
		return;
	if (playlistwin_item_visible(pos))
		return;

	bottom = MAX(0, get_playlist_length() - playlistwin_list->pl_num_visible);
	row = CLAMP(pos - playlistwin_list->pl_num_visible / 2, 0, bottom);
	playlistwin_set_toprow(row);
}

void playlistwin_create_mask(void)
{
}

static void playlist_apply_shade(SkinnedWindow * sw, gboolean shaded)
{
	(void) sw;

	if (shaded)
	{
		show_widget(playlistwin_sinfo);
		playlistwin_shade->pb_nx = 128;
		playlistwin_shade->pb_ny = 45;
		playlistwin_shade->pb_px = 150;
		playlistwin_shade->pb_py = 42;
		playlistwin_close->pb_nx = 138;
		playlistwin_close->pb_ny = 45;
	}
	else
	{
		hide_widget(playlistwin_sinfo);
		playlistwin_shade->pb_nx = 157;
		playlistwin_shade->pb_ny = 3;
		playlistwin_shade->pb_px = 62;
		playlistwin_shade->pb_py = 42;
		playlistwin_close->pb_nx = 167;
		playlistwin_close->pb_ny = 3;
	}

	playlistwin_set_hints();
}

void playlistwin_set_shade(gboolean shaded)
{
	mainwin_menu_set_checked("opt-playlist-shade", shaded);
	skinnedwin_set_shade(playlist_sw, shaded);
}

void playlistwin_scroll(int num)
{
	playlistwin_list->pl_first += num;
	playlistwin_update_list();
}

void playlistwin_select_all(void)
{
	playlist_select_all(TRUE);
	playlistwin_list->pl_prev_selected = 0;
	playlistwin_list->pl_prev_min = 0;
	playlistwin_list->pl_prev_max = get_playlist_length()-1;
	playlistwin_update_list();
}

void playlistwin_select_none(void)
{
	playlist_select_all(FALSE);
	playlistwin_list->pl_prev_selected = -1;
	playlistwin_list->pl_prev_min = -1;
	playlistwin_update_list();
}

void playlistwin_inverse_selection(void)
{
	playlist_select_invert_all();
	playlistwin_list->pl_prev_selected=-1;
	playlistwin_list->pl_prev_min=-1;
	playlistwin_update_list();
}

static void playlist_configure_hook(SkinnedWindow * sw, WidgetEvent * event)
{
	GtkWidget *window = skinnedwin_window(sw);

	if (!gtk_widget_get_visible(window))
		return;

	if (cfg.show_wm_decorations || hint_move_resize_available())
	{
		gint scale = cfg.doublesize + 1;

		if (event->width / scale != cfg.playlist_width ||
		    (event->height / scale != cfg.playlist_height &&
		     event->height != 14 * scale))
			playlistwin_queue_resize(event->width / scale,
						 event->height / scale);
	}

	skinnedwin_record_position(sw);
}

void playlistwin_set_scale(void)
{
	playlist_list_set_font(cfg.playlist_font, cfg.playlist_font_scale);
	playlistwin_set_hints();
	dock_resize_widget(playlistwin, PLAYLIST_WIDTH, PLAYLIST_HEIGHT);
	util_set_default_window_size(GTK_WINDOW(playlistwin),
				     PLAYLIST_WIDTH, PLAYLIST_HEIGHT);
	playlistwin_create_mask();
	skinnedwin_queue_redraw(playlist_sw);
	draw_playlist_window(TRUE);
}

static int playlistwin_delete(GtkWidget * w, gpointer data)
{
	playlistwin_show(FALSE);
	return TRUE;
}

static void playlistwin_set_hints(void)
{
	gint scale = cfg.doublesize + 1;
	gint min_height;

	if (!cfg.show_wm_decorations && !hint_move_resize_available())
		return;

	min_height = cfg.playlist_shaded ? 14 * scale : 116 * scale;
	gtk_widget_set_size_request(playlistwin,
				    util_to_logical(275 * scale),
				    util_to_logical(min_height));
}

static void playlist_paint_bg(SkinnedWindow * sw, cairo_t * cr)
{
	(void) sw;
	(void) cr;

	playlistwin_draw_frame();
}

void draw_playlist_window(gboolean force)
{
	if (playlistwin_list)
		playlist_notify_set_viewport(playlistwin_list->pl_first,
					     playlistwin_list->pl_num_visible);
	skinnedwin_draw(playlist_sw, force);
}


static gint playlist_skin_width(void)
{
	return cfg.playlist_width;
}

static gint playlist_skin_height(void)
{
	return cfg.playlist_height;
}

static gint playlist_scale(void)
{
	return cfg.doublesize + 1;
}

static void playlist_shown(SkinnedWindow * sw)
{
	(void) sw;

	tbutton_set_toggled(mainwin_pl, TRUE);
	playlistwin_set_toprow(0);
	playlist_check_pos_current();
	hint_set_always(cfg.always_on_top);
	hint_set_sticky(cfg.sticky);
	hint_set_skip_winlist(playlistwin);
}

static void playlist_hidden(SkinnedWindow * sw)
{
	(void) sw;

	tbutton_set_toggled(mainwin_pl, FALSE);
}

static void playlist_apply_scale(SkinnedWindow * sw)
{
	(void) sw;

	playlistwin_set_scale();
}

static void playlist_connect_events(SkinnedWindow * sw, GtkWidget * window,
				    GtkWidget * area)
{
	(void) sw;

	playlistwin = window;
	playlistwin_area = area;

	playlistwin_set_hints();
	hint_set_skip_winlist(window);
	util_set_cursor(window);
	gtk_widget_insert_action_group(window, "pl",
				       G_ACTION_GROUP(playlistwin_menu_actions));

	widget_connect_close(window, playlistwin_delete, NULL);
	widget_connect_click_full(window, playlistwin_press, playlistwin_release,
				  dock_move_cancel, NULL);
	widget_connect_motion(window, playlistwin_motion, NULL);
	widget_connect_scroll(window, playlistwin_scroll_event, NULL);
	widget_connect_focus(window, playlistwin_focus_in, playlistwin_focus_out, NULL);
	mainwin_install_accelerators(window);
	widget_connect_key(window, playlistwin_keypress, NULL);
	xmms_drop_dest_set(window, G_CALLBACK(playlistwin_drop));
}

static const SkinnedWindowSpec playlist_spec = {
	.title = "XMMS Playlist",
	.xclass = "XMMS_Playlist",
	.role = SKINNED_ROLE_PLAYLIST,
	.resizable = TRUE,
	.mask = SKINNED_MASK_NONE,
	.shade_height = 14,
	.skin_width = playlist_skin_width,
	.skin_height = playlist_skin_height,
	.scale = playlist_scale,
	.shaded = &cfg.playlist_shaded,
	.visible = &cfg.playlist_visible,
	.pos_x = &cfg.playlist_display_x,
	.pos_y = &cfg.playlist_display_y,
	.surface = &playlistwin_bg,
	.widgets = &playlistwin_wlist,
	.paint_bg = playlist_paint_bg,
	.configure_hook = playlist_configure_hook,
	.apply_shade = playlist_apply_shade,
	.apply_scale = playlist_apply_scale,
	.shown = playlist_shown,
	.hidden = playlist_hidden,
	.connect_events = playlist_connect_events
};


void playlistwin_create(void)
{
	playlistwin_build_menus();

	playlist_sw = skinnedwin_create(&playlist_spec);
	playlistwin_create_widgets();

	playlistwin_update_info();
}

void playlistwin_recreate(void)
{
	playlistwin_sort_popover = NULL;
	playlistwin_sub_popover = NULL;
	playlistwin_popup_popover = NULL;

	skinnedwin_recreate(playlist_sw);
}


void playlistwin_show(gboolean show)
{
	mainwin_menu_set_checked("gen-show-playlist", show);
	skinnedwin_show(playlist_sw, show);
}
