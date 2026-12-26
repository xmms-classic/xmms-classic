/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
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
#ifndef PLAYLIST_NOTIFY_H
#define PLAYLIST_NOTIFY_H

#include <pthread.h>

typedef void (*PlaylistNotifyListCallback)(gpointer user_data);

void playlist_notify_init(pthread_t main_thread);
guint playlist_notify_add_list_listener(PlaylistNotifyListCallback callback,
					gpointer user_data);
void playlist_notify_remove_list_listener(guint id);
void playlist_notify_list(void);
void playlist_notify_position(void);
void playlist_notify_check_position(int pos);
void playlist_notify_clear(void);
void playlist_notify_info_text(void);
void playlist_notify_song_info(int rate, int freq, int nch);
void playlist_notify_playback_start(void);
void playlist_notify_playback_started(const char *filename);
void playlist_notify_set_viewport(int first, int count);
void playlist_notify_get_viewport(int *first, int *count);

#endif
