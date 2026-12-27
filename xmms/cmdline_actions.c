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
#include "cmdline_actions.h"

void cmdline_playlist_clear(gboolean local, gint session)
{
	if (local)
	{
		playlist_clear();
		mainwin_clear_song_info();
		mainwin_set_info_text();
	}
	else
		xmms_remote_playlist_clear(session);
}

gint cmdline_playlist_length(gboolean local, gint session)
{
	if (local)
		return get_playlist_length();
	return xmms_remote_get_playlist_length(session);
}

void cmdline_playlist_add(gboolean local, gint session, GList *files)
{
	GList *node;

	if (!local)
	{
		xmms_remote_playlist_add(session, files);
		return;
	}
	for (node = files; node; node = g_list_next(node))
		playlist_add_url_string(node->data);
}

void cmdline_playqueue_add(gboolean local, gint session, gint pos)
{
	if (local)
		playlist_queue_position(pos);
	else
		xmms_remote_playqueue_add(session, pos);
}

void cmdline_set_playlist_pos(gboolean local, gint session, gint pos)
{
	if (local)
	{
		if (pos < get_playlist_length())
			playlist_set_position(pos);
	}
	else
		xmms_remote_set_playlist_pos(session, pos);
}

void cmdline_play(gboolean local, gint session)
{
	if (!local)
	{
		xmms_remote_play(session);
		return;
	}
	if (get_input_paused())
		input_pause();
	else if (get_playlist_length())
		playlist_play();
	else
		mainwin_eject_pushed();
}

void cmdline_playlist_prev(gboolean local, gint session)
{
	if (local)
		playlist_prev();
	else
		xmms_remote_playlist_prev(session);
}

void cmdline_pause(gboolean local, gint session)
{
	if (local)
		input_pause();
	else
		xmms_remote_pause(session);
}

void cmdline_stop(gboolean local, gint session)
{
	if (local)
	{
		input_stop();
		mainwin_clear_song_info();
	}
	else
		xmms_remote_stop(session);
}

void cmdline_playlist_next(gboolean local, gint session)
{
	if (local)
		playlist_next();
	else
		xmms_remote_playlist_next(session);
}

void cmdline_play_pause(gboolean local, gint session)
{
	if (!local)
	{
		xmms_remote_play_pause(session);
		return;
	}
	if (get_input_playing())
		input_pause();
	else
		playlist_play();
}

gboolean cmdline_is_shuffle(gboolean local, gint session)
{
	if (local)
		return cfg.shuffle;
	return xmms_remote_is_shuffle(session);
}

void cmdline_toggle_shuffle(gboolean local, gint session)
{
	if (local)
	{
		gboolean toggled = !cfg.shuffle;

		mainwin_shuffle_pushed(toggled);
		tbutton_set_toggled(mainwin_shuffle, toggled);
	}
	else
		xmms_remote_toggle_shuffle(session);
}

gboolean cmdline_is_repeat(gboolean local, gint session)
{
	if (local)
		return cfg.repeat;
	return xmms_remote_is_repeat(session);
}

void cmdline_toggle_repeat(gboolean local, gint session)
{
	if (local)
	{
		gboolean toggled = !cfg.repeat;

		mainwin_repeat_pushed(toggled);
		tbutton_set_toggled(mainwin_repeat, toggled);
	}
	else
		xmms_remote_toggle_repeat(session);
}

gboolean cmdline_is_advance(gboolean local, gint session)
{
	if (local)
		return !cfg.no_playlist_advance;
	return xmms_remote_is_advance(session);
}

void cmdline_toggle_advance(gboolean local, gint session)
{
	if (local)
		mainwin_advance_pushed(!cfg.no_playlist_advance);
	else
		xmms_remote_toggle_advance(session);
}

void cmdline_main_win_toggle(gboolean local, gint session,
				    gboolean show)
{
	if (local)
		mainwin_show(show);
	else
		xmms_remote_main_win_toggle(session, show);
}

void cmdline_show_all_windows(gboolean local, gint session)
{
	if (local)
		mainwin_show_all_windows();
	else
		xmms_remote_show_all_windows(session);
}

void cmdline_show_skinned_windows(gboolean local, gint session)
{
	if (local)
		mainwin_show_skinned_windows();
	else
		xmms_remote_show_skinned_windows(session);
}

void cmdline_quit(gboolean local, gint session)
{
	if (local)
		mainwin_quit_cb();
	else
		xmms_remote_quit(session);
}

