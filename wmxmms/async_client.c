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
#include "async_client.h"

#include <string.h>

#include "libxmms/xmmsctrl.h"

#define STATE_WAIT_MS 100
#define STATE_POLL_US (100 * 1000)

typedef enum
{
	WMX_CMD_PLAY,
	WMX_CMD_PAUSE,
	WMX_CMD_EJECT,
	WMX_CMD_PREV,
	WMX_CMD_NEXT,
	WMX_CMD_STOP,
	WMX_CMD_VOLUME,
	WMX_CMD_TOGGLE_MAIN,
	WMX_CMD_TOGGLE_PLAYLIST,
	WMX_CMD_SEEK,
	WMX_CMD_PLAYLIST_CLEAR,
	WMX_CMD_PLAYLIST_ADD,
	WMX_CMD_PLAYLIST_PLAY
}
WmxCommandKind;

typedef struct
{
	WmxCommandKind kind;
	gint value;
	gint scale;
	gchar *text;
}
WmxCommand;

typedef struct
{
	gint playlist_pos;
	guint64 playback_id;
}
WmxTrackQuery;

struct WmxAsyncClient
{
	gint session;
	gboolean want_title;
	volatile gint stopping;
	GMutex lock;
	GCond cond;
	GQueue commands;
	GQueue queries;
	WmxClientState state;
	GThread *state_thread;
	GThread *command_thread;
	GThread *query_thread;
};

static void command_free(gpointer data)
{
	WmxCommand *command = data;

	if (!command)
		return;
	g_free(command->text);
	g_free(command);
}
static void queue_command(WmxAsyncClient *client, WmxCommand *command)
{
	g_mutex_lock(&client->lock);
	if (command->kind == WMX_CMD_VOLUME)
	{
		WmxCommand *tail = g_queue_peek_tail(&client->commands);

		if (tail && tail->kind == WMX_CMD_VOLUME)
		{
			tail->value = command->value;
			g_mutex_unlock(&client->lock);
			command_free(command);
			return;
		}
	}
	g_queue_push_tail(&client->commands, command);
	g_cond_broadcast(&client->cond);
	g_mutex_unlock(&client->lock);
}
static void enqueue_simple(WmxAsyncClient *client, WmxCommandKind kind)
{
	WmxCommand *command;

	if (!client)
		return;
	command = g_new0(WmxCommand, 1);
	command->kind = kind;
	queue_command(client, command);
}
static void execute_command(WmxAsyncClient *client, WmxCommand *command)
{
	switch (command->kind)
	{
	case WMX_CMD_PLAY:
	case WMX_CMD_PLAYLIST_PLAY:
		xmms_remote_play(client->session);
		break;
	case WMX_CMD_PAUSE:
		xmms_remote_pause(client->session);
		break;
	case WMX_CMD_EJECT:
		xmms_remote_eject(client->session);
		break;
	case WMX_CMD_PREV:
		xmms_remote_playlist_prev(client->session);
		break;
	case WMX_CMD_NEXT:
		xmms_remote_playlist_next(client->session);
		break;
	case WMX_CMD_STOP:
		xmms_remote_stop(client->session);
		break;
	case WMX_CMD_VOLUME:
		xmms_remote_set_main_volume(client->session, command->value);
		break;
	case WMX_CMD_TOGGLE_MAIN:
		xmms_remote_main_win_toggle(client->session,
			!xmms_remote_is_main_win(client->session));
		break;
	case WMX_CMD_TOGGLE_PLAYLIST:
		xmms_remote_pl_win_toggle(client->session,
			!xmms_remote_is_pl_win(client->session));
		break;
	case WMX_CMD_SEEK:
		if (command->scale > 0)
		{
			gint pos = xmms_remote_get_playlist_pos(client->session);
			gint len = xmms_remote_get_playlist_time(client->session,
								pos);

			if (len >= 0)
				xmms_remote_jump_to_time(client->session,
					(command->value * len) / command->scale);
		}
		break;
	case WMX_CMD_PLAYLIST_CLEAR:
		xmms_remote_playlist_clear(client->session);
		break;
	case WMX_CMD_PLAYLIST_ADD:
		if (command->text)
			xmms_remote_playlist_add_url_string(client->session,
							    command->text);
		break;
	}
}
static gpointer command_worker(gpointer data)
{
	WmxAsyncClient *client = data;

	for (;;)
	{
		WmxCommand *command;

		g_mutex_lock(&client->lock);
		while (g_queue_is_empty(&client->commands) &&
		       !g_atomic_int_get(&client->stopping))
			g_cond_wait(&client->cond, &client->lock);
		if (g_atomic_int_get(&client->stopping))
		{
			g_mutex_unlock(&client->lock);
			break;
		}
		command = g_queue_pop_head(&client->commands);
		g_mutex_unlock(&client->lock);
		execute_command(client, command);
		command_free(command);
	}
	return NULL;
}
static void request_track_length(WmxAsyncClient *client, gint pos,
				 guint64 playback_id)
{
	WmxTrackQuery *query;

	if (!client || pos < 0)
		return;
	query = g_new0(WmxTrackQuery, 1);
	query->playlist_pos = pos;
	query->playback_id = playback_id;
	g_mutex_lock(&client->lock);
	if (!g_atomic_int_get(&client->stopping))
	{
		g_queue_push_tail(&client->queries, query);
		g_cond_broadcast(&client->cond);
		g_mutex_unlock(&client->lock);
		return;
	}
	g_mutex_unlock(&client->lock);
	g_free(query);
}
static gpointer query_worker(gpointer data)
{
	WmxAsyncClient *client = data;

	for (;;)
	{
		WmxTrackQuery *query;
		gint len;

		g_mutex_lock(&client->lock);
		while (g_queue_is_empty(&client->queries) &&
		       !g_atomic_int_get(&client->stopping))
			g_cond_wait(&client->cond, &client->lock);
		if (g_atomic_int_get(&client->stopping))
		{
			g_mutex_unlock(&client->lock);
			break;
		}
		query = g_queue_pop_head(&client->queries);
		g_mutex_unlock(&client->lock);
		len = xmms_remote_get_playlist_time(client->session,
						    query->playlist_pos);
		g_mutex_lock(&client->lock);
		if (client->state.mode == WMX_PLAYBACK_MODE_SUBSCRIBED &&
		    client->state.playback_id == query->playback_id &&
		    client->state.playlist_pos == query->playlist_pos)
			client->state.track_len = len;
		g_mutex_unlock(&client->lock);
		g_free(query);
	}
	return NULL;
}
static void update_subscribed(WmxAsyncClient *client,
			      const WmxPlaybackState *playback,
			      gint *query_pos, guint64 *query_id)
{
	WmxClientState *state = &client->state;
	gboolean track_changed;
	gint pos = (gint) playback->playlist_pos;

	g_mutex_lock(&client->lock);
	track_changed = !state->running ||
		state->mode != WMX_PLAYBACK_MODE_SUBSCRIBED ||
		state->playback_id != playback->playback_id ||
		state->playlist_pos != pos ||
		state->generation != playback->generation ||
		playback->replaced;
	state->running = TRUE;
	state->mode = WMX_PLAYBACK_MODE_SUBSCRIBED;
	state->playing = playback->playing;
	state->paused = playback->paused;
	state->volume_left = playback->volume_left;
	state->volume_right = playback->volume_right;
	state->playlist_pos = pos;
	state->playlist_length = playback->playlist_length;
	state->time_ms = playback->time_ms;
	state->playback_id = playback->playback_id;
	state->generation = playback->generation;
	state->replaced = playback->replaced;
	state->shutdown = playback->shutdown;
	g_strlcpy(state->title, playback->title, sizeof (state->title));
	if (track_changed)
		state->track_len = -1;
	g_mutex_unlock(&client->lock);
	if (pos >= 0 && !playback->shutdown &&
	    (pos != *query_pos || playback->playback_id != *query_id ||
	     playback->replaced))
	{
		*query_pos = pos;
		*query_id = playback->playback_id;
		request_track_length(client, pos, playback->playback_id);
	}
}
static void poll_fallback(WmxAsyncClient *client)
{
	WmxClientState next;
	gboolean running;

	memset(&next, 0, sizeof (next));
	next.mode = WMX_PLAYBACK_MODE_FALLBACK;
	next.track_len = -1;
	running = xmms_remote_is_running(client->session);
	if (g_atomic_int_get(&client->stopping))
		return;
	next.running = running;
	if (running)
	{
		gint vl = 0;
		gint vr = 0;
		gint pos = xmms_remote_get_playlist_pos(client->session);
		gboolean playing = xmms_remote_is_playing(client->session);
		gint time = playing ?
			xmms_remote_get_output_time(client->session) : 0;

		xmms_remote_get_volume(client->session, &vl, &vr);
		next.playing = playing;
		next.volume_left = vl;
		next.volume_right = vr;
		next.playlist_pos = pos;
		next.track_len = pos >= 0 ?
			xmms_remote_get_playlist_time(client->session, pos) : -1;
		next.time_ms = time;
		if (client->want_title && pos >= 0)
		{
			gchar *title = xmms_remote_get_playlist_title(
				client->session, pos);

			if (title)
			{
				g_strlcpy(next.title, title,
					  sizeof (next.title));
				g_free(title);
			}
		}
	}
	if (g_atomic_int_get(&client->stopping))
		return;
	g_mutex_lock(&client->lock);
	client->state = next;
	g_mutex_unlock(&client->lock);
}
static gpointer state_worker(gpointer data)
{
	WmxAsyncClient *client = data;
	WmxPlaybackClient *playback = wmx_playback_client_new(client->session);
	gint query_pos = -2;
	guint64 query_id = 0;

	while (!g_atomic_int_get(&client->stopping))
	{
		WmxPlaybackState state;
		WmxPlaybackMode mode = wmx_playback_client_update(
			playback, STATE_WAIT_MS, &state);

		if (g_atomic_int_get(&client->stopping))
			break;
		if (mode == WMX_PLAYBACK_MODE_SUBSCRIBED)
		{
			update_subscribed(client, &state, &query_pos, &query_id);
		}
		else
		{
			poll_fallback(client);
			if (!g_atomic_int_get(&client->stopping))
				g_usleep(STATE_POLL_US);
		}
	}
	wmx_playback_client_free(playback);
	return NULL;
}
WmxAsyncClient *wmx_async_client_new(gint session, gboolean want_title)
{
	WmxAsyncClient *client = g_new0(WmxAsyncClient, 1);

	client->session = session;
	client->want_title = want_title;
	client->state.mode = WMX_PLAYBACK_MODE_FALLBACK;
	client->state.track_len = -1;
	g_mutex_init(&client->lock);
	g_cond_init(&client->cond);
	g_queue_init(&client->commands);
	g_queue_init(&client->queries);
	client->state_thread = g_thread_new("wmx-state", state_worker,
					    client);
	client->command_thread = g_thread_new("wmx-command", command_worker,
					      client);
	client->query_thread = g_thread_new("wmx-query", query_worker, client);
	return client;
}
void wmx_async_client_free(WmxAsyncClient *client)
{
	if (!client)
		return;
	g_atomic_int_set(&client->stopping, 1);
	g_mutex_lock(&client->lock);
	g_cond_broadcast(&client->cond);
	g_mutex_unlock(&client->lock);
	g_thread_join(client->state_thread);
	g_thread_join(client->command_thread);
	g_thread_join(client->query_thread);
	while (!g_queue_is_empty(&client->commands))
		command_free(g_queue_pop_head(&client->commands));
	while (!g_queue_is_empty(&client->queries))
		g_free(g_queue_pop_head(&client->queries));
	g_cond_clear(&client->cond);
	g_mutex_clear(&client->lock);
	g_free(client);
}
void wmx_async_client_get_state(WmxAsyncClient *client,
				WmxClientState *state)
{
	if (!state)
		return;
	if (!client)
	{
		memset(state, 0, sizeof (*state));
		state->mode = WMX_PLAYBACK_MODE_FALLBACK;
		state->track_len = -1;
		return;
	}
	g_mutex_lock(&client->lock);
	*state = client->state;
	g_mutex_unlock(&client->lock);
}
void wmx_async_client_set_volume(WmxAsyncClient *client, gint volume)
{
	WmxCommand *command;

	if (!client)
		return;
	command = g_new0(WmxCommand, 1);
	command->kind = WMX_CMD_VOLUME;
	command->value = volume;
	queue_command(client, command);
}
void wmx_async_client_play(WmxAsyncClient *client)
{
	enqueue_simple(client, WMX_CMD_PLAY);
}
void wmx_async_client_pause(WmxAsyncClient *client)
{
	enqueue_simple(client, WMX_CMD_PAUSE);
}
void wmx_async_client_eject(WmxAsyncClient *client)
{
	enqueue_simple(client, WMX_CMD_EJECT);
}
void wmx_async_client_prev(WmxAsyncClient *client)
{
	enqueue_simple(client, WMX_CMD_PREV);
}
void wmx_async_client_next(WmxAsyncClient *client)
{
	enqueue_simple(client, WMX_CMD_NEXT);
}
void wmx_async_client_stop(WmxAsyncClient *client)
{
	enqueue_simple(client, WMX_CMD_STOP);
}
void wmx_async_client_toggle_main_window(WmxAsyncClient *client)
{
	enqueue_simple(client, WMX_CMD_TOGGLE_MAIN);
}
void wmx_async_client_toggle_playlist_window(WmxAsyncClient *client)
{
	enqueue_simple(client, WMX_CMD_TOGGLE_PLAYLIST);
}
void wmx_async_client_seek(WmxAsyncClient *client, gint position, gint scale)
{
	WmxCommand *command;

	if (!client || scale <= 0)
		return;
	command = g_new0(WmxCommand, 1);
	command->kind = WMX_CMD_SEEK;
	command->value = CLAMP(position, 0, scale);
	command->scale = scale;
	queue_command(client, command);
}
void wmx_async_client_playlist_clear(WmxAsyncClient *client)
{
	enqueue_simple(client, WMX_CMD_PLAYLIST_CLEAR);
}
void wmx_async_client_playlist_add_url(WmxAsyncClient *client,
				       const gchar *url)
{
	WmxCommand *command;

	if (!client || !url)
		return;
	command = g_new0(WmxCommand, 1);
	command->kind = WMX_CMD_PLAYLIST_ADD;
	command->text = g_strdup(url);
	queue_command(client, command);
}
