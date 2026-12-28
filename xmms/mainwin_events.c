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

#include "libxmms/trace_input.h"
#include "main_internal.h"
#include "window_placement.h"

void mainwin_release(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{

	if (dock_is_moving(mainwin))
	{
		dock_move_release(mainwin);
	}
	event->x /= util_to_logical_scale(cfg.doublesize + 1);
	event->y /= util_to_logical_scale(cfg.doublesize + 1);
	handle_release_cb(mainwin_wlist, widget, event);

	skinnedwin_draw(main_sw, FALSE);

}

void mainwin_motion(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	if (dock_is_moving(mainwin))
	{
		dock_move_motion(mainwin, event);
	}
	else
	{
		widget_event_update_pointer(widget, event);
		event->x /= util_to_logical_scale(cfg.doublesize + 1);
		event->y /= util_to_logical_scale(cfg.doublesize + 1);
		handle_motion_cb(mainwin_wlist, widget, event);
		skinnedwin_draw(main_sw, FALSE);
	}

}

static gboolean inside_sensitive_widgets(gint x, gint y)
{
	return mainwin_menu_inside(x, y) || mainwin_controls_inside(x, y) ||
		mainwin_view_inside(x, y);
}

gboolean mainwin_scroll_event(GtkWidget * widget,
				     WidgetEvent * event,
				     gpointer callback_data)
{
	switch (event->direction)
	{
		case GDK_SCROLL_UP:
			mainwin_set_volume_diff(cfg.mouse_change);
			break;
		case GDK_SCROLL_DOWN:
			mainwin_set_volume_diff(-cfg.mouse_change);
			break;
		case GDK_SCROLL_RIGHT:
			if (playlist_get_current_length() != -1)
				input_seek(CLAMP(input_get_time() +
						 cfg.mouse_change * 1000,
						 0,
						 playlist_get_current_length()) / 1000);
			break;
		case GDK_SCROLL_LEFT:
			if (playlist_get_current_length() != -1)
				input_seek(CLAMP(input_get_time() -
						 cfg.mouse_change * 1000,
						 0,
						 playlist_get_current_length()) / 1000);
			break;
		default:
			return FALSE;
	}
	return TRUE;
}

void mainwin_press(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	event->x /= util_to_logical_scale(cfg.doublesize + 1);
	event->y /= util_to_logical_scale(cfg.doublesize + 1);

	if ((event->button == 4 || event->button == 5) &&
	    event->n_press == 1)
	{
		int d = cfg.mouse_change;
		if (event->button == 5)
			d *= -1;
		mainwin_set_volume_diff(d);
	}

	if ((event->button == 6 || event->button == 7) &&
	    event->n_press == 1 &&
	    playlist_get_current_length() != -1)
	{
		int d = cfg.mouse_change * 1000;
		if (event->button == 6)
			d *= -1;

		input_seek(CLAMP(input_get_time() + d, 0,
				 playlist_get_current_length()) / 1000);
	}

	if (event->button == 1 && event->n_press == 1 &&
	    !inside_sensitive_widgets(event->x, event->y) &&
	    (cfg.easy_move || event->y < 14))
	{
		mainwin_raise_widget(mainwin);
		skinnedwin_raise(equalizer_sw);
		skinnedwin_raise(playlist_sw);
		window_placement_cancel_pending();
		dock_move_press(dock_window_list, mainwin, event, TRUE);
	}
	else if (event->button == 1 && event->n_press == 2 &&
		 event->y < 14 && !inside_sensitive_widgets(event->x, event->y))
	{
		window_placement_cancel_pending();
		mainwin_set_shade(!cfg.player_shaded);
		if (dock_is_moving(mainwin))
			dock_move_release(mainwin);
	}
	else if (event->button == 1 && event->n_press == 2 &&
		 inside_widget(event->x, event->y, mainwin_info))
	{
		playlist_fileinfo_current();
	}
	else
	{
		handle_press_cb(mainwin_wlist, widget, event);
		skinnedwin_draw(main_sw, FALSE);
	}

	if ((event->button == 1) && event->n_press != 2 &&
	    (inside_widget(event->x, event->y, mainwin_vis) ||
	     inside_widget(event->x, event->y, mainwin_svis)))
	{
		cfg.vis_type++;
		if (cfg.vis_type > VIS_OFF)
			cfg.vis_type = VIS_ANALYZER;
		mainwin_vis_set_type(cfg.vis_type);
	}
	if (event->button == 3)
	{
		if (inside_widget(event->x, event->y, mainwin_info))
		{
			util_menu_popup(mainwin_songname_menu_model(),
					event->x_root, event->y_root);
		}
		else if (inside_widget(event->x, event->y, mainwin_vis) ||
			 inside_widget(event->x, event->y, mainwin_svis))
		{
			util_menu_popup(mainwin_vis_menu, event->x_root,
					event->y_root);
		}
		else
		{
			util_menu_popup(mainwin_general_menu,
					event->x_root, event->y_root + 2);
		}
	}
	if (event->button == 1)
	{
		if ((event->x > 35 && event->x < 100 &&
		     event->y > 25 && event->y < 40) ||
		    mainwin_view_shaded_time_inside(event->x, event->y))
		{
			if (cfg.timer_mode == TIMER_ELAPSED)
				set_timer_mode(TIMER_REMAINING);
			else
				set_timer_mode(TIMER_ELAPSED);
		}

	}
}

void mainwin_focus_in(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	mainwin_focus = 1;
	if (!cfg.player_visible)
	{
		if (cfg.playlist_visible)
			skinnedwin_raise(playlist_sw);
		else if (cfg.equalizer_visible)
			skinnedwin_raise(equalizer_sw);
	}
	mainwin_menubtn->pb_allow_draw = TRUE;
	mainwin_minimize->pb_allow_draw = TRUE;
	mainwin_shade->pb_allow_draw = TRUE;
	mainwin_close->pb_allow_draw = TRUE;
	skinnedwin_draw(main_sw, TRUE);
}

void mainwin_focus_out(GtkWidget * widget, WidgetEvent * event, gpointer callback_data)
{
	mainwin_focus = 0;
	mainwin_menubtn->pb_allow_draw = FALSE;
	mainwin_minimize->pb_allow_draw = FALSE;
	mainwin_shade->pb_allow_draw = FALSE;
	mainwin_close->pb_allow_draw = FALSE;
	skinnedwin_draw(main_sw, TRUE);
}

gboolean mainwin_keypress(GtkWidget * w, WidgetEvent * event, gpointer data)
{
	XMMS_TRACE_CALLBACK("player.key");

	switch(event->keyval)
	{
	case GDK_KEY_Up:
	case GDK_KEY_KP_Up:
		mainwin_set_volume_diff(2);
		break;
	case GDK_KEY_Down:
	case GDK_KEY_KP_Down:
		mainwin_set_volume_diff(-2);
		break;
	case GDK_KEY_Left:
	case GDK_KEY_KP_Left:
		if(playlist_get_current_length() != -1)
			input_seek(CLAMP(input_get_time() - 5000, 0, playlist_get_current_length()) / 1000);
		break;
	case GDK_KEY_Right:
	case GDK_KEY_KP_Right:
		if(playlist_get_current_length() != -1)
			input_seek(CLAMP(input_get_time() + 5000, 0, playlist_get_current_length()) / 1000);
		break;
	default:
		return FALSE;

	}

	return TRUE;
}
