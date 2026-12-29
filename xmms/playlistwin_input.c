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
#include "libxmms/trace_input.h"
#include "playlistwin_internal.h"
#include "window_placement.h"

#define REGION_L(x1,x2,y1,y2)			\
(event->x >= (x1) && event->x < (x2) &&		\
 event->y >= cfg.playlist_height - (y1) &&	\
 event->y < cfg.playlist_height - (y2))
#define REGION_R(x1,x2,y1,y2)			\
(event->x >= cfg.playlist_width - (x1) &&	\
 event->x < cfg.playlist_width - (x2) &&	\
 event->y >= cfg.playlist_height - (y1) &&	\
 event->y < cfg.playlist_height - (y2))

static int playlistwin_resizing, playlistwin_resize_x, playlistwin_resize_y;

static void playlistwin_paste_ready(GObject * source, GAsyncResult * res,
				    gpointer user_data)
{
	GError *error = NULL;
	gchar *text;

	text = gdk_clipboard_read_text_finish(GDK_CLIPBOARD(source), res,
					      &error);
	if (error)
	{
		g_error_free(error);
		return;
	}
	if (text)
	{
		playlist_add_url_string(text);
		g_free(text);
	}
}

void playlistwin_release(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	if (playlist_popup_open())
	{
		playlist_popup_destroy();
		return;
	}

	if (event->button == 3)
		return;

	event->x /= util_to_logical_scale(cfg.doublesize + 1);
	event->y /= util_to_logical_scale(cfg.doublesize + 1);

	if (playlistwin_resizing)
		playlistwin_resizing = FALSE;
	else if (dock_is_moving(playlistwin))
		dock_move_release(playlistwin);
	else
	{
		handle_release_cb(playlistwin_wlist, widget, event);
		playlist_popup_destroy();
		draw_playlist_window(FALSE);
	}
}

void playlistwin_motion(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	if (playlist_popup_open())
	{
		playlist_popup_track(event->x, event->y);
		return;
	}

	event->x /= util_to_logical_scale(cfg.doublesize + 1);
	event->y /= util_to_logical_scale(cfg.doublesize + 1);

	if (playlistwin_resizing)
	{
		playlistwin_resize_grip(event->x + playlistwin_resize_x,
					event->y + playlistwin_resize_y);
		util_set_default_window_size(GTK_WINDOW(playlistwin),
					     PLAYLIST_WIDTH, PLAYLIST_HEIGHT);
		playlistwin_create_mask();
		skinnedwin_queue_redraw(playlist_sw);
		draw_playlist_window(TRUE);
	}
	else if (dock_is_moving(playlistwin))
	{
		dock_move_motion(playlistwin, event);
	}
	else
	{
		handle_motion_cb(playlistwin_wlist, widget, event);
		draw_playlist_window(FALSE);
	}
}

void playlistwin_press(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	int xpos, ypos;
	int scale = cfg.doublesize + 1;

	if (playlist_popup_open())
		return;

	event->x /= util_to_logical_scale(cfg.doublesize + 1);
	event->y /= util_to_logical_scale(cfg.doublesize + 1);

	dock_get_widget_pos(playlistwin, &xpos, &ypos);
	if (event->button == 1 && !cfg.show_wm_decorations &&
	    ((!cfg.playlist_shaded && event->x > cfg.playlist_width - 20 &&
	      event->y > cfg.playlist_height - 20) ||
	     (cfg.playlist_shaded &&
	      event->x >= cfg.playlist_width - 31 &&
	      event->x < cfg.playlist_width - 22)))
	{
		window_placement_cancel_pending();
		if (hint_move_resize_available())
		{
			hint_move_resize(playlistwin, event->x_root,
					 event->y_root, FALSE);
		}
		else
		{
			playlistwin_resizing = TRUE;
			playlistwin_resize_grip_begin(
				cfg.playlist_width, cfg.playlist_height);
			playlistwin_resize_x = cfg.playlist_width - event->x;
			playlistwin_resize_y = cfg.playlist_height - event->y;
			skinnedwin_raise(playlist_sw);
		}
	}
	else if (event->button == 1 && REGION_L(12, 37, 29, 11))
	{
		int nx[] = {0, 0, 0}, ny[] = {111, 130, 149};
		int sx[] = {23, 23, 23}, sy[] = {111, 130, 149};
		int barx = 48, bary = 111;

		playlist_popup(xpos + 12 * scale,
			       ypos + (cfg.playlist_height - (3 * 18) - 11) * scale, 3,
			       nx, ny, sx, sy, barx, bary,
			       ADD_URL, playlistwin_popup_handler);
	}
	else if (event->button == 1 && REGION_L(41, 66, 29, 11))
	{
		int nx[] = {54, 54, 54, 54}, ny[] = {168, 111, 130, 149};
		int sx[] = {77, 77, 77, 77}, sy[] = {168, 111, 130, 149};
		int barx = 100, bary = 111;

		playlist_popup(xpos + 41 * scale,
			       ypos + (cfg.playlist_height - (4 * 18) - 11) * scale,  4,
			       nx, ny, sx, sy, barx, bary,
			       SUB_MISC, playlistwin_popup_handler);
	}
	else if (event->button == 1 && REGION_L(70, 95, 29, 11))
	{
		int nx[] = {104, 104, 104}, ny[] = {111, 130, 149};
		int sx[] = {127, 127, 127}, sy[] = {111, 130, 149};
		int barx = 150, bary = 111;

		playlist_popup(xpos + 70 * scale,
			       ypos + (cfg.playlist_height - (3 * 18) - 11) * scale, 3,
			       nx, ny, sx, sy, barx, bary,
			       SEL_INV, playlistwin_popup_handler);
	}
	else if (event->button == 1 && REGION_L(99, 124, 29, 11))
	{
		int nx[] = {154, 154, 154}, ny[] = {111, 130, 149};
		int sx[] = {177, 177, 177}, sy[] = {111, 130, 149};
		int barx = 200, bary = 111;

		playlist_popup(xpos + 99 * scale,
			       ypos + (cfg.playlist_height - (3 * 18) - 11) * scale, 3,
			       nx, ny, sx, sy, barx, bary,
			       MISC_SORT, playlistwin_popup_handler);
	}
	else if (event->button == 1 && REGION_R(46, 23, 29, 11))
	{
		int nx[] = {204, 204, 204}, ny[] = {111, 130, 149};
		int sx[] = {227, 227, 227}, sy[] = {111, 130, 149};
		int barx = 250, bary = 111;

		playlist_popup(xpos + (cfg.playlist_width - 46) * scale,
			       ypos + (cfg.playlist_height - (3 * 18) - 11) * scale, 3,
			       nx, ny, sx, sy, barx, bary,
			       PLIST_NEW, playlistwin_popup_handler);
	}
	else if (event->button == 1 && REGION_R(82, 54, 15, 9))
	{
		if (cfg.timer_mode == TIMER_ELAPSED)
			cfg.timer_mode = TIMER_REMAINING;
		else
			cfg.timer_mode = TIMER_ELAPSED;
	}
	else if (event->button == 2 && (event->n_press == 1) &&
		inside_widget(event->x, event->y, playlistwin_list))
	{
		gdk_clipboard_read_text_async(gdk_display_get_primary_clipboard
					      (gdk_display_get_default()),
					      NULL, playlistwin_paste_ready,
					      NULL);
	}
	else if (cfg.playlist_width >= 350 && REGION_R(223, 151, 26, 10))
	{
		if (event->button == 1)
		{
			cfg.vis_type++;
			if (cfg.vis_type > VIS_OFF)
				cfg.vis_type = VIS_ANALYZER;
			mainwin_vis_set_type(cfg.vis_type);
		}
		else if (event->button == 3)
		{
			util_menu_popup(mainwin_vis_menu, event->x_root,
					event->y_root);
		}
	}
	else if (event->button == 1 && event->n_press == 1 &&
		 !inside_sensitive_widgets(event->x, event->y) &&
		 (cfg.easy_move || event->y < 14))
	{
		window_placement_cancel_pending();
		if (hint_move_resize_available())
		{
			hint_move_resize(playlistwin, event->x_root,
					 event->y_root, TRUE);
		}
		else
		{
			skinnedwin_raise(playlist_sw);
			dock_move_press(dock_window_list, playlistwin,
					event, FALSE);
		}
	}
	else if (event->button == 1 && event->n_press == 2 &&
		 !inside_sensitive_widgets(event->x, event->y) && event->y < 14)
	{
		playlistwin_set_shade(!cfg.playlist_shaded);
		if(dock_is_moving(playlistwin))
			dock_move_release(playlistwin);
	}
	else if (event->button == 3)
	{
		if (!inside_widget(event->x, event->y, playlistwin_list))
			util_menu_popup(mainwin_general_menu,
					event->x_root, event->y_root + 2);
		else
		{
			int pos, sensitive;

			pos = playlist_list_get_playlist_position(playlistwin_list,
								  event->x, event->y);
			if (pos != -1)
				pos++;
			sensitive = pos != -1;

			playlistwin_menu_set_sensitive("view-file-info",
						       sensitive);
			playlistwin_menu_set_sensitive("queue", sensitive);

			playlistwin_set_sensitive_sortmenu();
			playlistwin_set_sensitive_popupmenu();

			playlistwin_popup_pos = pos;
			playlistwin_pop_menu(&playlistwin_popup_popover,
					     playlistwin_popup_menu,
					     event->x_root, event->y_root + 5);
		}
	}
	else if (event->button == 4)
		playlistwin_scroll(-3);
	else if(event->button == 5)
		playlistwin_scroll(3);
	else
	{
		handle_press_cb(playlistwin_wlist, widget, event);
		draw_playlist_window(FALSE);
	}
}

gboolean playlistwin_scroll_event(GtkWidget * widget,
					 WidgetEvent * event,
					 gpointer callback_data)
{
	if (cfg.playlist_shaded)
		return FALSE;

	if (event->direction == GDK_SCROLL_UP)
		playlistwin_scroll(-3);
	else if (event->direction == GDK_SCROLL_DOWN)
		playlistwin_scroll(3);
	else
		return FALSE;

	return TRUE;
}

static void playlistwin_keypress_up_down_handler(PlayList_List *pl, gboolean up, guint state)
{
	if ((state & GDK_ALT_MASK) && (state & GDK_SHIFT_MASK))
		return;
	if (!(state & GDK_ALT_MASK))
		playlist_select_all(FALSE);

	if (pl->pl_prev_selected == -1 ||
	    (!playlistwin_item_visible(pl->pl_prev_selected) &&
	     !(state & (GDK_SHIFT_MASK | GDK_ALT_MASK) &&
	       pl->pl_prev_min != -1)))
	{
		pl->pl_prev_selected = pl->pl_first;
	}
	else if (state & GDK_SHIFT_MASK)
	{
		if (pl->pl_prev_min == -1)
		{
			pl->pl_prev_max = pl->pl_prev_selected;
			pl->pl_prev_min = pl->pl_prev_selected;
		}
		pl->pl_prev_max += (up ? -1 : 1);
		pl->pl_prev_max =
			CLAMP(pl->pl_prev_max, 0, get_playlist_length() - 1);

		pl->pl_first = MIN(pl->pl_first, pl->pl_prev_max);
		pl->pl_first = MAX(pl->pl_first, pl->pl_prev_max -
				   pl->pl_num_visible + 1);
		playlist_select_range(pl->pl_prev_min, pl->pl_prev_max, TRUE);
		return;
	}
	else if (state & GDK_ALT_MASK)
	{
		if (up)
			playlist_list_move_up(pl);
		else
			playlist_list_move_down(pl);

		if (pl->pl_prev_min != -1)
		{
			if (pl->pl_prev_min < pl->pl_first)
				pl->pl_first = pl->pl_prev_min;
			else if (pl->pl_prev_max >= (pl->pl_first + pl->pl_num_visible))
				pl->pl_first = pl->pl_prev_max - pl->pl_num_visible + 1;
		}
		return;
	}
	else if (up)
		pl->pl_prev_selected--;
	else
		pl->pl_prev_selected++;

	pl->pl_prev_selected =
		CLAMP(pl->pl_prev_selected, 0, get_playlist_length() - 1);

	if (pl->pl_prev_selected < pl->pl_first)
		pl->pl_first--;
	else if (pl->pl_prev_selected >= (pl->pl_first + pl->pl_num_visible))
		pl->pl_first++;

	playlist_select_range(pl->pl_prev_selected, pl->pl_prev_selected, TRUE);
	pl->pl_prev_min = -1;

}

gboolean playlistwin_keypress(GtkWidget * w, WidgetEvent * event, gpointer data)
{
	XMMS_TRACE_CALLBACK("playlist.key");
	guint keyval;
	gboolean refresh = TRUE;

	if (cfg.playlist_shaded)
		return mainwin_keypress(mainwin, event, NULL);

	switch (keyval = event->keyval)
	{
		case GDK_KEY_KP_Up:
		case GDK_KEY_KP_Down:
		case GDK_KEY_Up:
		case GDK_KEY_Down:
			playlistwin_keypress_up_down_handler(
				playlistwin_list,
				keyval == GDK_KEY_Up || keyval == GDK_KEY_KP_Up,
				event->state);
			break;
		case GDK_KEY_Page_Up:
			playlistwin_scroll(-playlistwin_list->pl_num_visible);
			break;
		case GDK_KEY_Page_Down:
			playlistwin_scroll(playlistwin_list->pl_num_visible);
			break;
		case GDK_KEY_Home:
			playlistwin_list->pl_first = 0;
			break;
		case GDK_KEY_End:
			playlistwin_list->pl_first = get_playlist_length() - playlistwin_list->pl_num_visible;
			break;
		case GDK_KEY_Return:
		case GDK_KEY_KP_Enter:
			if (playlistwin_list->pl_prev_selected > -1)
			{
				playlist_set_position(playlistwin_list->pl_prev_selected);
				if (!get_input_playing())
					playlist_play();
			}
			refresh = FALSE;
			break;
		case GDK_KEY_Delete:
			if (event->state & GDK_CONTROL_MASK)
				playlist_delete(TRUE);
			else
				playlist_delete(FALSE);
			refresh = FALSE;
			break;
		case GDK_KEY_Insert:
			if(event->state & GDK_SHIFT_MASK)
				playlistwin_show_dirbrowser();
			else if(event->state & GDK_ALT_MASK)
				playlistwin_show_add_url_window();
			else
				playlistwin_show_filebrowser();
			refresh=FALSE;
			break;
		default:
			if (keyval == GDK_KEY_3 &&
			    (event->state & GDK_CONTROL_MASK) &&
			    !(event->state & GDK_ALT_MASK))
			{
				playlistwin_popup_pos = 0;
				playlistwin_popup_menu_callback(NULL,
								MISC_FILEINFO,
								NULL);
			}
			else if (keyval == GDK_KEY_Q &&
				 (event->state & GDK_ALT_MASK) &&
				 !(event->state & GDK_CONTROL_MASK))
			{
				playlistwin_popup_pos = 0;
				playlistwin_popup_menu_callback(NULL,
								MISC_QUEUE_MANAGER,
								NULL);
			}
			else if (keyval == GDK_KEY_Q &&
				 !(event->state & (GDK_CONTROL_MASK |
						   GDK_ALT_MASK)))
			{
				playlistwin_popup_pos = 0;
				playlistwin_popup_menu_callback(NULL,
								MISC_QUEUE,
								NULL);
			}
			else
				return mainwin_keypress(mainwin, event, NULL);
			refresh = FALSE;
			break;
	}
	if (refresh)
		playlistwin_update_list();

	return TRUE;
}

gboolean playlistwin_drop(GtkDropTarget * target, const GValue * value,
				 gdouble x, gdouble y, gpointer user_data)
{
	gchar *text = xmms_drop_text(value);
	guint pos;

	if (!text)
		return FALSE;

	x /= util_to_logical_scale(cfg.doublesize + 1);
	y /= util_to_logical_scale(cfg.doublesize + 1);
	if (inside_widget(x, y, playlistwin_list))
	{
		pos = ((y - ((Widget *) playlistwin_list)->y) / playlistwin_list->pl_fheight) + playlistwin_list->pl_first;
		if (pos > get_playlist_length())
			pos = get_playlist_length();
		playlist_ins_url_string(text, pos);
	}
	else
		playlist_add_url_string(text);

	g_free(text);
	return TRUE;
}
