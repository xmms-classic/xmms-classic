/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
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
#ifndef WMXMMS_ASYNC_CLIENT_H
#define WMXMMS_ASYNC_CLIENT_H

#include <glib.h>

#include "playback_client.h"

typedef struct WmxAsyncClient WmxAsyncClient;

typedef struct
{
	gboolean running;
	WmxPlaybackMode mode;
	gboolean playing;
	gboolean paused;
	gint volume_left;
	gint volume_right;
	gint playlist_pos;
	gint playlist_length;
	gint time_ms;
	gint track_len;
	guint64 playback_id;
	guint64 generation;
	gboolean replaced;
	gboolean shutdown;
	gchar title[XMMS_CTRL_PLAYBACK_TITLE_MAX];
}
WmxClientState;

WmxAsyncClient *wmx_async_client_new(gint session, gboolean want_title);
void wmx_async_client_free(WmxAsyncClient *client);
void wmx_async_client_get_state(WmxAsyncClient *client,
				WmxClientState *state);
void wmx_async_client_set_volume(WmxAsyncClient *client, gint volume);
void wmx_async_client_play(WmxAsyncClient *client);
void wmx_async_client_pause(WmxAsyncClient *client);
void wmx_async_client_eject(WmxAsyncClient *client);
void wmx_async_client_prev(WmxAsyncClient *client);
void wmx_async_client_next(WmxAsyncClient *client);
void wmx_async_client_stop(WmxAsyncClient *client);
void wmx_async_client_toggle_main_window(WmxAsyncClient *client);
void wmx_async_client_toggle_playlist_window(WmxAsyncClient *client);
void wmx_async_client_seek(WmxAsyncClient *client, gint position, gint scale);
void wmx_async_client_playlist_clear(WmxAsyncClient *client);
void wmx_async_client_playlist_add_url(WmxAsyncClient *client,
				       const gchar *url);
#endif
