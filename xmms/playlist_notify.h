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

#include <glib.h>
#include <pthread.h>

typedef struct
{
	guint64 playback_id;
	gint playlist_pos;
	const gchar *filename;
	const gchar *title;
	gint length;
	gint rate;
	gint freq;
	gint nch;
}
PlaylistNotifyMetadata;

typedef struct
{
	guint64 playback_id;
	gint time_ms;
}
PlaylistNotifyPosition;

typedef struct
{
	gboolean shuffle;
	gboolean repeat;
	gboolean advance;
}
PlaylistNotifyState;

typedef struct
{
	guint64 playback_id;
	guint64 state_token;
}
PlaylistNotifyToken;

typedef enum
{
	PLAYLIST_NOTIFY_TRANSITION_STARTED,
	PLAYLIST_NOTIFY_TRANSITION_STOPPED,
	PLAYLIST_NOTIFY_TRANSITION_ENDED
}
PlaylistNotifyTransitionKind;

typedef struct
{
	PlaylistNotifyTransitionKind kind;
	guint64 playback_id;
	gint playlist_pos;
	const gchar *filename;
	const gchar *title;
	gint length;
	gint rate;
	gint freq;
	gint nch;
	gboolean playing;
}
PlaylistNotifyTransition;

/*
 * Identity of one playback session.  Input plugins capture it when playback
 * starts and pass it with every metadata and status callback, so a callback
 * is judged from the identity it carries instead of the thread it runs on.
 */
typedef struct
{
	guint64 playback_id;
	guint64 epoch;
}
PlaybackIdentity;

typedef void (*PlaylistNotifyListCallback)(gpointer user_data);
typedef void (*PlaylistNotifyMetadataCallback)(
	const PlaylistNotifyMetadata *metadata, gpointer user_data);
typedef void (*PlaylistNotifyPositionCallback)(
	const PlaylistNotifyPosition *position, gpointer user_data);
typedef void (*PlaylistNotifyStateCallback)(
	const PlaylistNotifyState *state, gpointer user_data);
typedef void (*PlaylistNotifyTransitionCallback)(
	const PlaylistNotifyTransition *transition, gpointer user_data);
typedef gint64 (*PlaylistNotifyClock)(void);

#define PLAYLIST_NOTIFY_POSITION_INTERVAL_MS 100

void playlist_notify_init(pthread_t main_thread);
guint playlist_notify_add_list_listener(PlaylistNotifyListCallback callback,
					gpointer user_data);
void playlist_notify_remove_list_listener(guint id);
guint playlist_notify_add_metadata_listener(
	PlaylistNotifyMetadataCallback callback, gpointer user_data);
void playlist_notify_remove_metadata_listener(guint id);
guint playlist_notify_add_position_listener(
	PlaylistNotifyPositionCallback callback, gpointer user_data);
void playlist_notify_remove_position_listener(guint id);
guint playlist_notify_add_state_listener(
	PlaylistNotifyStateCallback callback, gpointer user_data);
void playlist_notify_remove_state_listener(guint id);
guint playlist_notify_add_transition_listener(
	PlaylistNotifyTransitionCallback callback, gpointer user_data);
void playlist_notify_remove_transition_listener(guint id);
void playlist_notify_list(void);
void playlist_notify_state(gboolean shuffle, gboolean repeat,
			   gboolean advance);
void playlist_notify_position(void);
void playlist_notify_check_position(int pos);
void playlist_notify_clear(void);
void playlist_notify_info_text(void);
void playlist_notify_info_text_set(const gchar *text);
void playlist_notify_info_text_discard(void);
void playlist_notify_song_info(int rate, int freq, int nch);
void playlist_notify_song_info_for(PlaylistNotifyToken token, int rate,
				   int freq, int nch);
PlaylistNotifyToken playlist_notify_callback_token(void);
gboolean playlist_notify_token_current(PlaylistNotifyToken token);
PlaybackIdentity playlist_notify_playback_identity(void);
gboolean playlist_notify_identity_current(PlaybackIdentity identity);
void playlist_notify_identity_snapshot(PlaybackIdentity *identity);
gboolean playlist_notify_identity_token_current(PlaybackIdentity identity,
						PlaylistNotifyToken *token);
void playlist_notify_info_text_set_identity(PlaybackIdentity identity,
					    const gchar *text);
guint64 playlist_notify_playback_id(void);
void playlist_notify_playback_position(gint time_ms);
void playlist_notify_set_position_clock(PlaylistNotifyClock clock);
guint playlist_notify_position_scheduled_delay_ms(void);
void playlist_notify_playback_seek(void);
void playlist_notify_playback_start(void);
void playlist_notify_playback_started(const char *filename);
void playlist_notify_set_viewport(int first, int count);
void playlist_notify_get_viewport(int *first, int *count);

#endif
