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
#include "playback_notify.h"

static GMutex listener_mutex;

typedef struct
{
	guint64 playback_id;
	guint64 track_epoch;
	guint64 state_token;
}
CallbackBinding;

static _Thread_local CallbackBinding callback_binding;
static _Thread_local gboolean callback_binding_set;

PlaylistNotifyToken playback_notify_callback_token(
	PlaylistNotifyToken current, guint64 track_epoch)
{
	CallbackBinding *binding = &callback_binding;

	if (!callback_binding_set)
	{
		binding->playback_id = current.playback_id;
		binding->track_epoch = track_epoch;
		binding->state_token = current.state_token;
		callback_binding_set = TRUE;
		return current;
	}
	if (binding->playback_id != current.playback_id ||
	    binding->track_epoch != track_epoch)
	{
		PlaylistNotifyToken stale = {
			binding->playback_id, binding->state_token
		};

		return stale;
	}
	if (binding->state_token != current.state_token)
	{
		PlaylistNotifyToken stale = {
			binding->playback_id, binding->state_token
		};

		binding->state_token = current.state_token;
		return stale;
	}
	return current;
}

typedef struct
{
	guint id;
	gpointer callback;
	gpointer user_data;
}
PlaybackListener;

static GSList *list_listeners;
static GSList *metadata_listeners;
static GSList *position_listeners;
static guint next_listener_id = 1;
static gint viewport_first, viewport_count;

static guint add_listener(GSList **list, gpointer callback, gpointer user_data)
{
	PlaybackListener *listener;

	if (!callback)
		return 0;
	listener = g_new0(PlaybackListener, 1);
	listener->callback = callback;
	listener->user_data = user_data;
	g_mutex_lock(&listener_mutex);
	listener->id = next_listener_id++;
	*list = g_slist_append(*list, listener);
	g_mutex_unlock(&listener_mutex);
	return listener->id;
}

static void remove_listener(GSList **list, guint id)
{
	GSList *node;

	if (!id)
		return;
	g_mutex_lock(&listener_mutex);
	for (node = *list; node; node = g_slist_next(node))
	{
		PlaybackListener *listener = node->data;

		if (listener->id != id)
			continue;
		*list = g_slist_delete_link(*list, node);
		g_free(listener);
		break;
	}
	g_mutex_unlock(&listener_mutex);
}

guint playlist_notify_add_list_listener(PlaylistNotifyListCallback callback,
					gpointer user_data)
{
	return add_listener(&list_listeners, (gpointer) callback,
			    user_data);
}

void playlist_notify_remove_list_listener(guint id)
{
	remove_listener(&list_listeners, id);
}

guint playlist_notify_add_metadata_listener(
	PlaylistNotifyMetadataCallback callback, gpointer user_data)
{
	return add_listener(&metadata_listeners, (gpointer) callback,
			    user_data);
}

void playlist_notify_remove_metadata_listener(guint id)
{
	remove_listener(&metadata_listeners, id);
}

guint playlist_notify_add_position_listener(
	PlaylistNotifyPositionCallback callback, gpointer user_data)
{
	return add_listener(&position_listeners, (gpointer) callback,
			    user_data);
}

void playlist_notify_remove_position_listener(guint id)
{
	remove_listener(&position_listeners, id);
}

static GSList *copy_listeners_locked(GSList *source)
{
	GSList *copy = NULL, *node;

	for (node = source; node; node = g_slist_next(node))
	{
		PlaybackListener *listener = g_new0(PlaybackListener, 1);

		*listener = *(PlaybackListener *) node->data;
		copy = g_slist_append(copy, listener);
	}
	return copy;
}

void playback_notify_dispatch_list(void)
{
	GSList *listeners, *node;

	g_mutex_lock(&listener_mutex);
	listeners = copy_listeners_locked(list_listeners);
	g_mutex_unlock(&listener_mutex);
	for (node = listeners; node; node = g_slist_next(node))
	{
		PlaybackListener *listener = node->data;

		((PlaylistNotifyListCallback) listener->callback)(
			listener->user_data);
	}
	g_slist_free_full(listeners, g_free);
}

void playback_notify_dispatch_metadata(
	const PlaylistNotifyMetadata *metadata)
{
	GSList *listeners, *node;

	g_mutex_lock(&listener_mutex);
	listeners = copy_listeners_locked(metadata_listeners);
	g_mutex_unlock(&listener_mutex);
	for (node = listeners; node; node = g_slist_next(node))
	{
		PlaybackListener *listener = node->data;

		((PlaylistNotifyMetadataCallback) listener->callback)(
			metadata, listener->user_data);
	}
	g_slist_free_full(listeners, g_free);
}

void playback_notify_dispatch_position(
	const PlaylistNotifyPosition *position)
{
	GSList *listeners, *node;

	g_mutex_lock(&listener_mutex);
	listeners = copy_listeners_locked(position_listeners);
	g_mutex_unlock(&listener_mutex);
	for (node = listeners; node; node = g_slist_next(node))
	{
		PlaybackListener *listener = node->data;

		((PlaylistNotifyPositionCallback) listener->callback)(
			position, listener->user_data);
	}
	g_slist_free_full(listeners, g_free);
}

void playlist_notify_set_viewport(int first, int count)
{
	g_atomic_int_set(&viewport_first, first);
	g_atomic_int_set(&viewport_count, count);
}

void playlist_notify_get_viewport(int *first, int *count)
{
	if (first)
		*first = g_atomic_int_get(&viewport_first);
	if (count)
		*count = g_atomic_int_get(&viewport_count);
}
