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
#include "playlist_notify.h"
#include "window_recovery_command.h"

static void set_timer_mode_menu_cb(TimerMode mode);

void mainwin_songname_menu_callback(gpointer cb_data, guint action, GtkWidget * w)
{
	switch (action)
	{
		case MAINWIN_SONGNAME_FILEINFO:
			playlist_fileinfo_current();
			break;
		case MAINWIN_SONGNAME_JTF:
			mainwin_jump_to_file();
			break;
		case MAINWIN_SONGNAME_JTT:
			mainwin_jump_to_time();
			break;
		case MAINWIN_SONGNAME_SCROLL:
			cfg.autoscroll = mainwin_menu_get_checked("song-autoscroll");
			textbox_set_scroll(mainwin_info, cfg.autoscroll);
			break;
		default:
			g_warning("unhandled songname menu item %u", action);
			break;
	}
}

void mainwin_options_menu_callback(gpointer cb_data, guint action, GtkWidget * w)
{
	switch (action)
	{
	case MAINWIN_OPT_PREFS:
		prefs_client_show("menu", FALSE);
		break;
	case MAINWIN_OPT_SKIN:
		show_skin_window();
		break;
	case MAINWIN_OPT_RELOADSKIN:
		reload_skin();
		break;
	case MAINWIN_OPT_SHUFFLE:
	{
		gboolean shuffle;
		shuffle = mainwin_menu_get_checked("opt-shuffle");
		tbutton_set_toggled(mainwin_shuffle, shuffle);
		playlist_set_shuffle(shuffle);
		break;
	}
	case MAINWIN_OPT_REPEAT:
		cfg.repeat = mainwin_menu_get_checked("opt-repeat");
		tbutton_set_toggled(mainwin_repeat, cfg.repeat);
		playlist_notify_state(cfg.shuffle, cfg.repeat,
				      !cfg.no_playlist_advance);
		break;
	case MAINWIN_OPT_TELAPSED:
		set_timer_mode_menu_cb(TIMER_ELAPSED);
		break;
	case MAINWIN_OPT_TREMAINING:
		set_timer_mode_menu_cb(TIMER_REMAINING);
		break;
	case MAINWIN_OPT_TDISPLAY:
		cfg.timer_minutes_only = mainwin_menu_get_checked("opt-timer-display");
		break;
	case MAINWIN_OPT_ALWAYS:
		mainwin_menurow->mr_always_selected = mainwin_menu_get_checked("opt-always-on-top");
		cfg.always_on_top = mainwin_menurow->mr_always_selected;
		draw_widget(mainwin_menurow);
		hint_set_always(cfg.always_on_top);
		break;
	case MAINWIN_OPT_STICKY:
		cfg.sticky = mainwin_menu_get_checked("opt-sticky");
		hint_set_sticky(cfg.sticky);
		break;
	case MAINWIN_OPT_WS:
		skinnedwin_set_shade(main_sw,
				     mainwin_menu_get_checked("opt-main-shade"));
		break;
	case MAINWIN_OPT_PWS:
		skinnedwin_set_shade(playlist_sw,
				     mainwin_menu_get_checked("opt-playlist-shade"));
		break;
	case MAINWIN_OPT_EQWS:
		skinnedwin_set_shade(equalizer_sw,
				     mainwin_menu_get_checked("opt-eq-shade"));
		break;
	case MAINWIN_OPT_DOUBLESIZE:
	{
		gboolean enlarged =
			mainwin_menu_get_checked("opt-double-size");

		if (cfg.skin_baseline_scale >= XMMS_SKIN_MAX_SCALE)
		{
			mainwin_menu_set_checked("opt-double-size",
						 cfg.skin_enlarge);
			break;
		}
		mainwin_menurow->mr_doublesize_selected = enlarged;
		draw_widget(mainwin_menurow);
		mainwin_set_enlarged(enlarged);
		break;
	}
	case MAINWIN_OPT_EASY_MOVE:
		cfg.easy_move = mainwin_menu_get_checked("opt-easy-move");
		break;
	case MAINWIN_OPT_NPA:
		cfg.no_playlist_advance = mainwin_menu_get_checked("opt-npa");
		playlist_notify_state(cfg.shuffle, cfg.repeat,
				      !cfg.no_playlist_advance);
		break;
	default:
		g_warning("unhandled options menu item %u", action);
		break;
	}
}

void mainwin_vis_menu_callback(gpointer cb_data, guint action, GtkWidget * w)
{
	switch (action)
	{
	case MAINWIN_VIS_ANALYZER:
	case MAINWIN_VIS_SCOPE:
	case MAINWIN_VIS_OFF:
		mainwin_vis_set_type_menu_cb(action - MAINWIN_VIS_ANALYZER);
		break;
	case MAINWIN_VIS_ANALYZER_NORMAL:
	case MAINWIN_VIS_ANALYZER_FIRE:
	case MAINWIN_VIS_ANALYZER_VLINES:
		mainwin_vis_set_analyzer_mode(action - MAINWIN_VIS_ANALYZER_NORMAL);
		break;
	case MAINWIN_VIS_ANALYZER_LINES:
	case MAINWIN_VIS_ANALYZER_BARS:
		mainwin_vis_set_analyzer_type(action - MAINWIN_VIS_ANALYZER_LINES);
		break;
	case MAINWIN_VIS_ANALYZER_PEAKS:
		cfg.analyzer_peaks = mainwin_menu_get_checked("vis-analyzer-peaks");
		break;
	case MAINWIN_VIS_SCOPE_DOT:
	case MAINWIN_VIS_SCOPE_LINE:
	case MAINWIN_VIS_SCOPE_SOLID:
		cfg.scope_mode = action - MAINWIN_VIS_SCOPE_DOT;
		break;
	case MAINWIN_VIS_VU_NORMAL:
	case MAINWIN_VIS_VU_SMOOTH:
		cfg.vu_mode = action - MAINWIN_VIS_VU_NORMAL;
		break;
	case MAINWIN_VIS_REFRESH_FULL:
	case MAINWIN_VIS_REFRESH_HALF:
	case MAINWIN_VIS_REFRESH_QUARTER:
	case MAINWIN_VIS_REFRESH_EIGHTH:
		mainwin_vis_set_refresh(action - MAINWIN_VIS_REFRESH_FULL);
		break;
	case MAINWIN_VIS_AFALLOFF_SLOWEST:
	case MAINWIN_VIS_AFALLOFF_SLOW:
	case MAINWIN_VIS_AFALLOFF_MEDIUM:
	case MAINWIN_VIS_AFALLOFF_FAST:
	case MAINWIN_VIS_AFALLOFF_FASTEST:
		mainwin_vis_set_afalloff(action - MAINWIN_VIS_AFALLOFF_SLOWEST);
		break;
	case MAINWIN_VIS_PFALLOFF_SLOWEST:
	case MAINWIN_VIS_PFALLOFF_SLOW:
	case MAINWIN_VIS_PFALLOFF_MEDIUM:
	case MAINWIN_VIS_PFALLOFF_FAST:
	case MAINWIN_VIS_PFALLOFF_FASTEST:
		mainwin_vis_set_pfalloff(action - MAINWIN_VIS_PFALLOFF_SLOWEST);
		break;
	case MAINWIN_VIS_PLUGINS:
		prefs_client_show("menu-vis", TRUE);
		break;
	default:
		g_warning("unhandled visualization menu item %u", action);
		break;
	}
}

void mainwin_general_menu_callback(gpointer cb_data, guint action, GtkWidget * w)
{
	switch (action)
	{
	case MAINWIN_GENERAL_ABOUT:
		prefs_client_show_about("menu");
		break;
	case MAINWIN_GENERAL_PLAYFILE:
		mainwin_eject_pushed();
		break;
	case MAINWIN_GENERAL_PLAYDIRECTORY:
		mainwin_show_dirbrowser();
		break;
	case MAINWIN_GENERAL_PLAYLOCATION:
		mainwin_show_add_url_window();
		break;
	case MAINWIN_GENERAL_FILEINFO:
		playlist_fileinfo_current();
		break;
	case MAINWIN_GENERAL_SHOWMWIN:
		skinnedwin_show(main_sw,
				mainwin_menu_get_checked("gen-show-main"));
		break;
	case MAINWIN_GENERAL_SHOWPLWIN:
		skinnedwin_show(playlist_sw,
				mainwin_menu_get_checked("gen-show-playlist"));
		break;
	case MAINWIN_GENERAL_SHOWEQWIN:
		skinnedwin_show(equalizer_sw,
				mainwin_menu_get_checked("gen-show-eq"));
		break;
	case MAINWIN_GENERAL_BRING_INTO_VIEW:
		window_recovery_bring_into_view();
		break;
	case MAINWIN_GENERAL_PREV:
		playlist_prev();
		break;
	case MAINWIN_GENERAL_PLAY:
		mainwin_play_pushed();
		break;
	case MAINWIN_GENERAL_PAUSE:
		input_pause();
		break;
	case MAINWIN_GENERAL_STOP:
		mainwin_stop_pushed();
		break;
	case MAINWIN_GENERAL_NEXT:
		playlist_next();
		break;
	case MAINWIN_GENERAL_BACK5SEC:
		if (get_input_playing() && playlist_get_current_length() != -1)
			input_seek((((input_get_time() / 1000) - 5 >= 0) ? (input_get_time() / 1000) - 5 : 0));
		break;
	case MAINWIN_GENERAL_FWD5SEC:
		if (get_input_playing() && playlist_get_current_length() != -1)
			input_seek(((((input_get_time() / 1000) + 5) < (playlist_get_current_length() / 1000)) ? ((input_get_time() / 1000) + 5) : ((playlist_get_current_length() / 1000) - 1)));
		break;
	case MAINWIN_GENERAL_START:
		playlist_set_position(0);
		break;
	case MAINWIN_GENERAL_BACK10:
		playlist_set_position((((get_playlist_position() - 10) >= 0) ? get_playlist_position() - 10 : 0));
		break;
	case MAINWIN_GENERAL_FWD10:
		playlist_set_position((((get_playlist_position() + 10) < get_playlist_length())? (get_playlist_position() + 10) : (get_playlist_length() - 1)));
		break;
	case MAINWIN_GENERAL_JTT:
		mainwin_jump_to_time();
		break;
	case MAINWIN_GENERAL_JTF:
		mainwin_jump_to_file();
		break;
	case MAINWIN_GENERAL_CQUEUE:
		playlist_clear_queue();
		break;
	case MAINWIN_GENERAL_EXIT:
		mainwin_quit_cb();
		break;
	default:
		g_warning("unhandled general menu item %u", action);
		break;
	}
}

void mainwin_mr_change(MenuRowItem i)
{
	switch (i)
	{
		case MENUROW_NONE:
			mainwin_set_info_text();
			break;
		case MENUROW_OPTIONS:
			mainwin_lock_info_text(_("OPTIONS MENU"));
			break;
		case MENUROW_ALWAYS:
			if (!hint_always_on_top_available())
			{
				if (mainwin_menurow->mr_always_selected)
					mainwin_lock_info_text(_("DISABLE ALWAYS ON TOP (N/A)"));
				else
					mainwin_lock_info_text(_("ENABLE ALWAYS ON TOP (N/A)"));
			}
			else if (mainwin_menurow->mr_always_selected)
				mainwin_lock_info_text(_("DISABLE ALWAYS ON TOP"));
			else
				mainwin_lock_info_text(_("ENABLE ALWAYS ON TOP"));
			break;
		case MENUROW_FILEINFOBOX:
			mainwin_lock_info_text(_("FILE INFO BOX"));
			break;
		case MENUROW_DOUBLESIZE:
			if (cfg.skin_baseline_scale >= XMMS_SKIN_MAX_SCALE)
				mainwin_lock_info_text(_("MAXIMUM SIZE"));
			else if (cfg.skin_baseline_scale >=
				 XMMS_SKIN_MAX_SCALE - 1)
			{
				if (mainwin_menurow->mr_doublesize_selected)
					mainwin_lock_info_text(
						_("DISABLE TRIPLE SIZE"));
				else
					mainwin_lock_info_text(
						_("ENABLE TRIPLE SIZE"));
			}
			else if (mainwin_menurow->mr_doublesize_selected)
				mainwin_lock_info_text(_("DISABLE DOUBLESIZE"));
			else
				mainwin_lock_info_text(_("ENABLE DOUBLESIZE"));
			break;
		case MENUROW_VISUALIZATION:
			mainwin_lock_info_text(_("VISUALIZATION MENU"));
			break;
	}
}

void mainwin_mr_release(MenuRowItem i)
{
	WidgetEvent event;

	memset(&event, 0, sizeof(event));
	widget_event_update_pointer(mainwin, &event);

	switch (i)
	{
		case MENUROW_OPTIONS:
			util_menu_popup(mainwin_options_menu, event.x_root,
					event.y_root);
			break;
		case MENUROW_ALWAYS:
			mainwin_menu_sync_checked("opt-always-on-top",
						  mainwin_menurow->mr_always_selected);
			break;
		case MENUROW_FILEINFOBOX:
			playlist_fileinfo_current();
			break;
		case MENUROW_DOUBLESIZE:
			if (cfg.skin_baseline_scale < XMMS_SKIN_MAX_SCALE)
				mainwin_menu_sync_checked("opt-double-size",
					mainwin_menurow->mr_doublesize_selected);
			break;
		case MENUROW_VISUALIZATION:
			util_menu_popup(mainwin_vis_menu, event.x_root,
					event.y_root);
			break;
		case MENUROW_NONE:
			break;
	}
	mainwin_release_info_text();
}

void set_timer_mode(TimerMode mode)
{
	mainwin_menu_sync_radio("opt-timer",
				mode == TIMER_ELAPSED ? MAINWIN_OPT_TELAPSED :
				MAINWIN_OPT_TREMAINING);
}

static void set_timer_mode_menu_cb(TimerMode mode)
{
	cfg.timer_mode = mode;
}
