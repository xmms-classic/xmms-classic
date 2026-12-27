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

#ifndef XMMS_CMDLINE_ACTIONS_H
#define XMMS_CMDLINE_ACTIONS_H

#include <glib.h>

void cmdline_playlist_clear(gboolean local, gint session);
gint cmdline_playlist_length(gboolean local, gint session);
void cmdline_playlist_add(gboolean local, gint session, GList *files);
void cmdline_playqueue_add(gboolean local, gint session, gint pos);
void cmdline_set_playlist_pos(gboolean local, gint session, gint pos);
void cmdline_play(gboolean local, gint session);
void cmdline_playlist_prev(gboolean local, gint session);
void cmdline_pause(gboolean local, gint session);
void cmdline_stop(gboolean local, gint session);
void cmdline_playlist_next(gboolean local, gint session);
void cmdline_play_pause(gboolean local, gint session);
gboolean cmdline_is_shuffle(gboolean local, gint session);
void cmdline_toggle_shuffle(gboolean local, gint session);
gboolean cmdline_is_repeat(gboolean local, gint session);
void cmdline_toggle_repeat(gboolean local, gint session);
gboolean cmdline_is_advance(gboolean local, gint session);
void cmdline_toggle_advance(gboolean local, gint session);
void cmdline_main_win_toggle(gboolean local, gint session, gboolean show);
void cmdline_show_all_windows(gboolean local, gint session);
void cmdline_show_skinned_windows(gboolean local, gint session);
void cmdline_quit(gboolean local, gint session);

#endif
