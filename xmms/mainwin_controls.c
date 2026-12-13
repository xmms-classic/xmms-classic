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

static PButton *mainwin_rew, *mainwin_play, *mainwin_pause, *mainwin_stop,
	*mainwin_fwd, *mainwin_eject;
static SButton *mainwin_srew, *mainwin_splay, *mainwin_spause,
	*mainwin_sstop, *mainwin_sfwd, *mainwin_seject;
static HSlider *mainwin_volume, *mainwin_position, *mainwin_sposition;

TButton *mainwin_shuffle, *mainwin_repeat, *mainwin_eq, *mainwin_pl;
HSlider *mainwin_balance;

void mainwin_controls_create_transport(void)
{
	mainwin_rew = create_pbutton(&mainwin_wlist, mainwin_bg, 16, 88, 23, 18, 0, 0, 0, 18, playlist_prev, SKIN_CBUTTONS);
	mainwin_play = create_pbutton(&mainwin_wlist, mainwin_bg, 39, 88, 23, 18, 23, 0, 23, 18, mainwin_play_pushed, SKIN_CBUTTONS);
	mainwin_pause = create_pbutton(&mainwin_wlist, mainwin_bg, 62, 88, 23, 18, 46, 0, 46, 18, input_pause, SKIN_CBUTTONS);
	mainwin_stop = create_pbutton(&mainwin_wlist, mainwin_bg, 85, 88, 23, 18, 69, 0, 69, 18, mainwin_stop_pushed, SKIN_CBUTTONS);
	mainwin_fwd = create_pbutton(&mainwin_wlist, mainwin_bg, 108, 88, 22, 18, 92, 0, 92, 18, playlist_next, SKIN_CBUTTONS);
	mainwin_eject = create_pbutton(&mainwin_wlist, mainwin_bg, 136, 89, 22, 16, 114, 0, 114, 16, mainwin_eject_pushed, SKIN_CBUTTONS);
}

void mainwin_controls_create_shaded_transport(void)
{
	mainwin_srew = create_sbutton(&mainwin_wlist, mainwin_bg, 169, 4, 8, 7, playlist_prev);
	mainwin_splay = create_sbutton(&mainwin_wlist, mainwin_bg, 177, 4, 10, 7, mainwin_play_pushed);
	mainwin_spause = create_sbutton(&mainwin_wlist, mainwin_bg, 187, 4, 10, 7, input_pause);
	mainwin_sstop = create_sbutton(&mainwin_wlist, mainwin_bg, 197, 4, 9, 7, mainwin_stop_pushed);
	mainwin_sfwd = create_sbutton(&mainwin_wlist, mainwin_bg, 206, 4, 8, 7, playlist_next);
	mainwin_seject = create_sbutton(&mainwin_wlist, mainwin_bg, 216, 4, 9, 7, mainwin_eject_pushed);
}

void mainwin_controls_create_toggles(void)
{
	mainwin_shuffle = create_tbutton(&mainwin_wlist, mainwin_bg, 164, 89, 46, 15, 28, 0, 28, 15, 28, 30, 28, 45, mainwin_shuffle_pushed, SKIN_SHUFREP);
	mainwin_repeat = create_tbutton(&mainwin_wlist, mainwin_bg, 210, 89, 28, 15, 0, 0, 0, 15, 0, 30, 0, 45, mainwin_repeat_pushed, SKIN_SHUFREP);

	mainwin_eq = create_tbutton(&mainwin_wlist, mainwin_bg, 219, 58, 23, 12, 0, 61, 46, 61, 0, 73, 46, 73, equalizerwin_show, SKIN_SHUFREP);
	tbutton_set_toggled(mainwin_eq, cfg.equalizer_visible);
	mainwin_pl = create_tbutton(&mainwin_wlist, mainwin_bg, 242, 58, 23, 12, 23, 61, 69, 61, 23, 73, 69, 73, mainwin_pl_pushed, SKIN_SHUFREP);
	tbutton_set_toggled(mainwin_pl, cfg.playlist_visible);
}

void mainwin_controls_create_sliders(void)
{
	mainwin_volume = create_hslider(&mainwin_wlist, mainwin_bg, 107, 57, 68, 13, 15, 422, 0, 422, 14, 11, 15, 0, 0, 51, mainwin_volume_framecb, mainwin_volume_motioncb, mainwin_volume_releasecb, SKIN_VOLUME);
	mainwin_balance = create_hslider(&mainwin_wlist, mainwin_bg, 177, 57, 38, 13, 15, 422, 0, 422, 14, 11, 15, 9, 0, 24, mainwin_balance_framecb, mainwin_balance_motioncb, mainwin_balance_releasecb, SKIN_BALANCE);
}

void mainwin_controls_create_progress(void)
{
	mainwin_position = create_hslider(&mainwin_wlist, mainwin_bg, 16, 72, 248, 10, 248, 0, 278, 0, 29, 10, 10, 0, 0, 219, NULL, mainwin_position_motioncb, mainwin_position_releasecb, SKIN_POSBAR);
	hide_widget(mainwin_position);

	mainwin_sposition = create_hslider(&mainwin_wlist, mainwin_bg, 226, 4, 17, 7, 17, 36, 17, 36, 3, 7, 36, 0, 1, 13, mainwin_spos_frame_cb, mainwin_spos_motion_cb, mainwin_spos_release_cb, SKIN_TITLEBAR);
	hide_widget(mainwin_sposition);
}

HSlider *mainwin_controls_volume_slider(void)
{
	return mainwin_volume;
}

HSlider *mainwin_controls_balance_slider(void)
{
	return mainwin_balance;
}

void mainwin_controls_set_shaded(gboolean shaded)
{
	if (shaded)
	{
		show_widget(mainwin_srew);
		show_widget(mainwin_splay);
		show_widget(mainwin_spause);
		show_widget(mainwin_sstop);
		show_widget(mainwin_sfwd);
		show_widget(mainwin_seject);

		if (get_input_playing() && playlist_get_current_length() != -1)
			show_widget(mainwin_sposition);
	}
	else
	{
		hide_widget(mainwin_srew);
		hide_widget(mainwin_splay);
		hide_widget(mainwin_spause);
		hide_widget(mainwin_sstop);
		hide_widget(mainwin_sfwd);
		hide_widget(mainwin_seject);
		hide_widget(mainwin_sposition);
	}
}

void mainwin_controls_set_progress(gint position, gint shaded_position)
{
	hslider_set_position(mainwin_position, position);
	hslider_set_position(mainwin_sposition, shaded_position);
}

gboolean mainwin_controls_shaded_progress_pressed(void)
{
	return mainwin_sposition->hs_pressed;
}

void mainwin_controls_set_progress_visible(gboolean position_visible,
					   gboolean shaded_visible)
{
	if (position_visible)
		show_widget(mainwin_position);
	else
		hide_widget(mainwin_position);

	if (shaded_visible)
		show_widget(mainwin_sposition);
	else
		hide_widget(mainwin_sposition);
}

void mainwin_controls_reset_progress(void)
{
	mainwin_position->hs_pressed = FALSE;
	mainwin_sposition->hs_pressed = FALSE;
}

void mainwin_eject_pushed(void)
{
	static GtkWidget *filebrowser;
	if (filebrowser != NULL)
	{
		mainwin_raise_widget(filebrowser);
		return;
	}
	filebrowser = util_create_filebrowser(TRUE);
	g_signal_connect(filebrowser, "destroy",
			 G_CALLBACK(mainwin_widget_destroyed), &filebrowser);
	widget_connect_key(filebrowser, util_dialog_keypress_cb, NULL);
}

void mainwin_play_pushed(void)
{
	if (get_input_paused())
	{
		input_pause();
		return;
	}
	if (get_playlist_length())
		playlist_play();
	else
		mainwin_eject_pushed();
}

void mainwin_stop_pushed(void)
{
	mainwin_clear_song_info();
	input_stop();
}

void mainwin_shuffle_pushed(gboolean toggled)
{
	mainwin_menu_sync_checked("opt-shuffle", toggled);
}

void mainwin_repeat_pushed(gboolean toggled)
{
	mainwin_menu_sync_checked("opt-repeat", toggled);
}

void mainwin_advance_pushed(gboolean toggled)
{
	mainwin_menu_sync_checked("opt-npa", toggled);
}

void mainwin_pl_pushed(gboolean toggled)
{
	playlistwin_show(toggled);
}

gint mainwin_spos_frame_cb(gint pos)
{
	if (mainwin_sposition)
	{
		if (pos < 6)
			mainwin_sposition->hs_knob_nx = mainwin_sposition->hs_knob_px = 17;
		else if (pos < 9)
			mainwin_sposition->hs_knob_nx = mainwin_sposition->hs_knob_px = 20;
		else
			mainwin_sposition->hs_knob_nx = mainwin_sposition->hs_knob_px = 23;
	}
	return 1;
}

void mainwin_spos_motion_cb(gint pos)
{
	gint time;
	gchar *tmp, *tmp2;

	pos--;

	time = ((playlist_get_current_length() / 1000) * pos) / 12;
	if (cfg.timer_mode == TIMER_REMAINING)
	{
		time = (playlist_get_current_length() / 1000) - time;
		tmp = g_strdup_printf("-%2.2d", time / 60);
	}
	else
		tmp = g_strdup_printf(" %2.2d", time / 60);
	tmp2 = g_strdup_printf("%2.2d", time % 60);
	mainwin_view_set_shaded_time_text(tmp, tmp2);
	g_free(tmp);
	g_free(tmp2);
}

void mainwin_spos_release_cb(gint pos)
{
	input_seek(((playlist_get_current_length() / 1000) * (pos - 1)) / 12);
}

void mainwin_position_motioncb(gint pos)
{
	gint length, time;
	gchar *buf;

	length = playlist_get_current_length() / 1000;
	time = (length * pos) / 219;
	buf = g_strdup_printf(_("SEEK TO: %d:%-2.2d/%d:%-2.2d (%d%%)"), time / 60, time % 60, length / 60, length % 60, (length != 0) ? (time * 100) / length : 0);
	mainwin_lock_info_text(buf);
	g_free(buf);
}

void mainwin_position_releasecb(gint pos)
{
	int length, time;

	length = playlist_get_current_length() / 1000;
	time = (length * pos) / 219;
	input_seek(time);
	mainwin_release_info_text();
}

gboolean mainwin_controls_inside(gint x, gint y)
{
	return inside_widget(x, y, mainwin_rew) ||
		inside_widget(x, y, mainwin_play) ||
		inside_widget(x, y, mainwin_pause) ||
		inside_widget(x, y, mainwin_stop) ||
		inside_widget(x, y, mainwin_fwd) ||
		inside_widget(x, y, mainwin_eject) ||
		inside_widget(x, y, mainwin_shuffle) ||
		inside_widget(x, y, mainwin_repeat) ||
		inside_widget(x, y, mainwin_pl) ||
		inside_widget(x, y, mainwin_eq) ||
		inside_widget(x, y, mainwin_volume) ||
		inside_widget(x, y, mainwin_balance) ||
		(inside_widget(x, y, mainwin_position) &&
		 ((Widget *) mainwin_position)->visible) ||
		inside_widget(x, y, mainwin_sposition) ||
		inside_widget(x, y, mainwin_srew) ||
		inside_widget(x, y, mainwin_splay) ||
		inside_widget(x, y, mainwin_spause) ||
		inside_widget(x, y, mainwin_sstop) ||
		inside_widget(x, y, mainwin_sfwd) ||
		inside_widget(x, y, mainwin_seject);
}
