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

#ifndef XMMS_LOCAL_ACTIONS_H
#define XMMS_LOCAL_ACTIONS_H

#include <glib.h>

void local_action_playlist_clear(void);
void local_action_playlist_add(GList *files);
void local_action_playqueue_add(gint pos);
void local_action_set_playlist_pos(gint pos);
void local_action_playlist_prev(void);
void local_action_playlist_next(void);
void local_action_play(void);
void local_action_pause(void);
void local_action_stop(void);
void local_action_play_pause(void);
void local_action_eject(void);
gboolean local_action_is_shuffle(void);
void local_action_toggle_shuffle(void);
gboolean local_action_is_repeat(void);
void local_action_toggle_repeat(void);
gboolean local_action_is_advance(void);
void local_action_toggle_advance(void);
void local_action_main_win_toggle(gboolean show);
void local_action_show_all_windows(void);
void local_action_show_skinned_windows(void);
void local_action_quit(void);

#endif
