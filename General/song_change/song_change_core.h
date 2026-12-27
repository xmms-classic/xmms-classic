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

#ifndef SONG_CHANGE_CORE_H
#define SONG_CHANGE_CORE_H

#include <glib.h>

typedef struct SongChangeActions SongChangeActions;
typedef void (*SongChangeActionRecorder)(const gchar *command,
					 gpointer user_data);

SongChangeActions *song_change_actions_new(void);
void song_change_actions_free(SongChangeActions *actions);
void song_change_actions_set_commands(SongChangeActions *actions,
				      const gchar *start, const gchar *after,
				      const gchar *end);
void song_change_actions_set_recorder(SongChangeActions *actions,
				      SongChangeActionRecorder recorder,
				      gpointer user_data);
void song_change_actions_start(SongChangeActions *actions);
void song_change_actions_stop(SongChangeActions *actions);

#endif
