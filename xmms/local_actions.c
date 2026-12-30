/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026  XMMS Classic contributors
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
#include "local_actions.h"
#include "playlist_internal.h"

void local_action_playlist_clear(void)
{
	playlist_clear();
	mainwin_clear_song_info();
	mainwin_set_info_text();
}

void local_action_playlist_add(GList *files)
{
	GList *node;

	for (node = files; node; node = g_list_next(node))
		playlist_add_url_string(node->data);
}

void local_action_playqueue_add(gint pos)
{
	if (pos >= 0 && pos < get_playlist_length())
		playlist_queue_position(pos);
}

void local_action_set_playlist_pos(gint pos)
{
	if (pos >= 0 && pos < get_playlist_length())
		playlist_set_position(pos);
}

void local_action_playlist_prev(void)
{
	playlist_prev();
}

void local_action_playlist_next(void)
{
	playlist_next();
}

void local_action_play(void)
{
	if (get_input_paused())
		input_pause();
	else if (get_playlist_length())
		playlist_play();
	else
		mainwin_eject_pushed();
}

void local_action_pause(void)
{
	input_pause();
}

void local_action_stop(void)
{
	playlist_import_cancel_deferred_play();
	input_stop();
	mainwin_clear_song_info();
}

void local_action_play_pause(void)
{
	if (get_input_playing())
		input_pause();
	else
		playlist_play();
}

void local_action_eject(void)
{
	mainwin_eject_pushed();
}

gboolean local_action_is_shuffle(void)
{
	return cfg.shuffle;
}

void local_action_toggle_shuffle(void)
{
	gboolean toggled = !cfg.shuffle;

	mainwin_shuffle_pushed(toggled);
	tbutton_set_toggled(mainwin_shuffle, toggled);
}

gboolean local_action_is_repeat(void)
{
	return cfg.repeat;
}

void local_action_toggle_repeat(void)
{
	gboolean toggled = !cfg.repeat;

	mainwin_repeat_pushed(toggled);
	tbutton_set_toggled(mainwin_repeat, toggled);
}

gboolean local_action_is_advance(void)
{
	return !cfg.no_playlist_advance;
}

void local_action_toggle_advance(void)
{
	mainwin_advance_pushed(!cfg.no_playlist_advance);
}

void local_action_main_win_toggle(gboolean show)
{
	mainwin_show(show);
}

void local_action_show_all_windows(void)
{
	mainwin_show_all_windows();
}

void local_action_show_skinned_windows(void)
{
	mainwin_show_skinned_windows();
}

void local_action_quit(void)
{
	mainwin_quit_cb();
}
