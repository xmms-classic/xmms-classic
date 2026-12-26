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

/*
 * Legacy InputPlugin callbacks carry no playback identity.  Bind each worker
 * thread to the epoch and token it first reports so a thread from a previous
 * track is rejected instead of becoming current again.  A new track needs a
 * new callback thread; a persistent pool thread is rejected rather than
 * rebinding, because rebinding would also accept genuinely stale callbacks
 * from a retired track.  On seek, the bound thread's next result is rejected
 * and then re-armed, because the legacy callback cannot distinguish an
 * in-flight pre-seek result from a fresh post-seek one.
 */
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
	gpointer user_data;
}
ListenerBase;

typedef struct
{
	ListenerBase base;
	PlaylistNotifyListCallback callback;
}
ListListener;

typedef struct
{
	ListenerBase base;
	PlaylistNotifyMetadataCallback callback;
}
MetadataListener;

typedef struct
{
	ListenerBase base;
	PlaylistNotifyPositionCallback callback;
}
PositionListener;

static GSList *list_listeners;
static GSList *metadata_listeners;
static GSList *position_listeners;
static guint next_listener_id = 1;
static gint viewport_first, viewport_count;

static guint register_listener(GSList **list, ListenerBase *base)
{
	guint id;

	g_mutex_lock(&listener_mutex);
	base->id = next_listener_id++;
	id = base->id;
	*list = g_slist_append(*list, base);
	g_mutex_unlock(&listener_mutex);
	return id;
}

static void unregister_listener(GSList **list, guint id)
{
	GSList *node;

	if (!id)
		return;
	g_mutex_lock(&listener_mutex);
	for (node = *list; node; node = g_slist_next(node))
	{
		ListenerBase *base = node->data;

		if (base->id != id)
			continue;
		*list = g_slist_delete_link(*list, node);
		g_free(base);
		break;
	}
	g_mutex_unlock(&listener_mutex);
}

guint playlist_notify_add_list_listener(PlaylistNotifyListCallback callback,
					gpointer user_data)
{
	ListListener *listener;

	if (!callback)
		return 0;
	listener = g_new0(ListListener, 1);
	listener->callback = callback;
	listener->base.user_data = user_data;
	return register_listener(&list_listeners, &listener->base);
}

void playlist_notify_remove_list_listener(guint id)
{
	unregister_listener(&list_listeners, id);
}

guint playlist_notify_add_metadata_listener(
	PlaylistNotifyMetadataCallback callback, gpointer user_data)
{
	MetadataListener *listener;

	if (!callback)
		return 0;
	listener = g_new0(MetadataListener, 1);
	listener->callback = callback;
	listener->base.user_data = user_data;
	return register_listener(&metadata_listeners, &listener->base);
}

void playlist_notify_remove_metadata_listener(guint id)
{
	unregister_listener(&metadata_listeners, id);
}

guint playlist_notify_add_position_listener(
	PlaylistNotifyPositionCallback callback, gpointer user_data)
{
	PositionListener *listener;

	if (!callback)
		return 0;
	listener = g_new0(PositionListener, 1);
	listener->callback = callback;
	listener->base.user_data = user_data;
	return register_listener(&position_listeners, &listener->base);
}

void playlist_notify_remove_position_listener(guint id)
{
	unregister_listener(&position_listeners, id);
}

static GSList *copy_listeners_locked(GSList *source, gsize size)
{
	GSList *copy = NULL, *node;

	for (node = source; node; node = g_slist_next(node))
	{
		gpointer data = g_memdup2(node->data, size);

		copy = g_slist_prepend(copy, data);
	}
	return g_slist_reverse(copy);
}

void playback_notify_dispatch_list(void)
{
	GSList *listeners, *node;

	g_mutex_lock(&listener_mutex);
	listeners = copy_listeners_locked(list_listeners, sizeof(ListListener));
	g_mutex_unlock(&listener_mutex);
	for (node = listeners; node; node = g_slist_next(node))
	{
		ListListener *listener = node->data;

		listener->callback(listener->base.user_data);
	}
	g_slist_free_full(listeners, g_free);
}

void playback_notify_dispatch_metadata(
	const PlaylistNotifyMetadata *metadata)
{
	GSList *listeners, *node;

	g_mutex_lock(&listener_mutex);
	listeners = copy_listeners_locked(metadata_listeners,
					  sizeof(MetadataListener));
	g_mutex_unlock(&listener_mutex);
	for (node = listeners; node; node = g_slist_next(node))
	{
		MetadataListener *listener = node->data;

		listener->callback(metadata, listener->base.user_data);
	}
	g_slist_free_full(listeners, g_free);
}

void playback_notify_dispatch_position(
	const PlaylistNotifyPosition *position)
{
	GSList *listeners, *node;

	g_mutex_lock(&listener_mutex);
	listeners = copy_listeners_locked(position_listeners,
					  sizeof(PositionListener));
	g_mutex_unlock(&listener_mutex);
	for (node = listeners; node; node = g_slist_next(node))
	{
		PositionListener *listener = node->data;

		listener->callback(position, listener->base.user_data);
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
