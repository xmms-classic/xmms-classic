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

/*
 * Input callbacks carry the identity captured at playback start, so freshness
 * is decided from that identity alone: a retired track's identity no longer
 * matches, while a persistent worker thread or the first callback after a
 * seek still carries the active identity and is accepted.
 */
PlaybackIdentity playlist_notify_playback_identity(void)
{
	PlaybackIdentity identity;

	playlist_notify_identity_snapshot(&identity);
	return identity;
}

gboolean playlist_notify_identity_current(PlaybackIdentity identity)
{
	PlaybackIdentity active;

	playlist_notify_identity_snapshot(&active);
	return identity.playback_id == active.playback_id &&
		identity.epoch == active.epoch;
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

typedef struct
{
	ListenerBase base;
	PlaylistNotifyStateCallback callback;
}
StateListener;

typedef struct
{
	ListenerBase base;
	PlaylistNotifyTransitionCallback callback;
}
TransitionListener;

static GSList *list_listeners;
static GSList *metadata_listeners;
static GSList *position_listeners;
static GSList *state_listeners;
static GSList *transition_listeners;
static guint next_listener_id = 1;
static gint viewport_first, viewport_count;

static GMutex state_mutex;
static PlaylistNotifyState pending_state;
static guint state_idle;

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

guint playlist_notify_add_state_listener(
	PlaylistNotifyStateCallback callback, gpointer user_data)
{
	StateListener *listener;

	if (!callback)
		return 0;
	listener = g_new0(StateListener, 1);
	listener->callback = callback;
	listener->base.user_data = user_data;
	return register_listener(&state_listeners, &listener->base);
}

void playlist_notify_remove_state_listener(guint id)
{
	unregister_listener(&state_listeners, id);
}

guint playlist_notify_add_transition_listener(
	PlaylistNotifyTransitionCallback callback, gpointer user_data)
{
	TransitionListener *listener;

	if (!callback)
		return 0;
	listener = g_new0(TransitionListener, 1);
	listener->callback = callback;
	listener->base.user_data = user_data;
	return register_listener(&transition_listeners, &listener->base);
}

void playlist_notify_remove_transition_listener(guint id)
{
	unregister_listener(&transition_listeners, id);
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

void playback_notify_dispatch_state(const PlaylistNotifyState *state)
{
	GSList *listeners, *node;

	g_mutex_lock(&listener_mutex);
	listeners = copy_listeners_locked(state_listeners,
					  sizeof(StateListener));
	g_mutex_unlock(&listener_mutex);
	for (node = listeners; node; node = g_slist_next(node))
	{
		StateListener *listener = node->data;

		listener->callback(state, listener->base.user_data);
	}
	g_slist_free_full(listeners, g_free);
}

static gboolean state_idle_cb(gpointer data)
{
	PlaylistNotifyState state;

	(void) data;
	g_mutex_lock(&state_mutex);
	state = pending_state;
	state_idle = 0;
	g_mutex_unlock(&state_mutex);
	playback_notify_dispatch_state(&state);
	return G_SOURCE_REMOVE;
}

void playback_notify_state(gboolean shuffle, gboolean repeat,
			   gboolean advance)
{
	g_mutex_lock(&state_mutex);
	pending_state.shuffle = shuffle;
	pending_state.repeat = repeat;
	pending_state.advance = advance;
	if (!state_idle)
		state_idle = g_idle_add(state_idle_cb, NULL);
	g_mutex_unlock(&state_mutex);
}

typedef struct
{
	PlaylistNotifyTransitionKind kind;
	guint64 playback_id;
	gint playlist_pos;
	gchar *filename;
	gchar *title;
	gint length;
	gint rate;
	gint freq;
	gint nch;
	gboolean playing;
}
PendingTransition;

static GMutex transition_mutex;
static GQueue transition_queue = G_QUEUE_INIT;
static guint transition_idle;
static guint64 recorded_start_id;
static gboolean recorded_start_valid;
static PendingTransition *pending_start;

static void pending_transition_free(PendingTransition *event)
{
	if (!event)
		return;
	g_free(event->filename);
	g_free(event->title);
	g_free(event);
}

static void pending_transition_set(PendingTransition *event,
				   PlaylistNotifyTransitionKind kind,
				   const PlaylistNotifyMetadata *metadata,
				   gboolean playing)
{
	event->kind = kind;
	event->playback_id = metadata->playback_id;
	event->playlist_pos = metadata->playlist_pos;
	event->filename = g_strdup(metadata->filename ? metadata->filename : "");
	event->title = g_strdup(metadata->title ? metadata->title : "");
	event->length = metadata->length;
	event->rate = metadata->rate;
	event->freq = metadata->freq;
	event->nch = metadata->nch;
	event->playing = playing;
}

static gboolean transition_idle_cb(gpointer data)
{
	GList *events, *node;

	(void) data;
	g_mutex_lock(&transition_mutex);
	events = transition_queue.head;
	g_queue_init(&transition_queue);
	transition_idle = 0;
	pending_start = NULL;
	g_mutex_unlock(&transition_mutex);
	for (node = events; node; node = g_list_next(node))
	{
		PendingTransition *event = node->data;
		PlaylistNotifyTransition transition = {
			.kind = event->kind,
			.playback_id = event->playback_id,
			.playlist_pos = event->playlist_pos,
			.filename = event->filename,
			.title = event->title,
			.length = event->length,
			.rate = event->rate,
			.freq = event->freq,
			.nch = event->nch,
			.playing = event->playing,
		};

		playback_notify_dispatch_transition(&transition);
		pending_transition_free(event);
	}
	g_list_free(events);
	return G_SOURCE_REMOVE;
}

void playback_notify_record_transition(PlaylistNotifyTransitionKind kind,
				       const PlaylistNotifyMetadata *metadata,
				       gboolean playing)
{
	PendingTransition *event;

	if (!metadata)
		return;
	g_mutex_lock(&transition_mutex);
	if (kind == PLAYLIST_NOTIFY_TRANSITION_STARTED &&
	    recorded_start_valid &&
	    metadata->playback_id == recorded_start_id)
	{
		if (pending_start &&
		    pending_start->playback_id == metadata->playback_id)
		{
			g_free(pending_start->filename);
			g_free(pending_start->title);
			pending_transition_set(pending_start, kind, metadata,
					       playing);
		}
		g_mutex_unlock(&transition_mutex);
		return;
	}
	event = g_new0(PendingTransition, 1);
	pending_transition_set(event, kind, metadata, playing);
	g_queue_push_tail(&transition_queue, event);
	if (kind == PLAYLIST_NOTIFY_TRANSITION_STARTED)
	{
		recorded_start_id = metadata->playback_id;
		recorded_start_valid = TRUE;
		pending_start = event;
	}
	else
		pending_start = NULL;
	if (!transition_idle)
		transition_idle = g_idle_add(transition_idle_cb, NULL);
	g_mutex_unlock(&transition_mutex);
}

void playback_notify_dispatch_transition(
	const PlaylistNotifyTransition *transition)
{
	GSList *listeners, *node;

	g_mutex_lock(&listener_mutex);
	listeners = copy_listeners_locked(transition_listeners,
					  sizeof(TransitionListener));
	g_mutex_unlock(&listener_mutex);
	for (node = listeners; node; node = g_slist_next(node))
	{
		TransitionListener *listener = node->data;

		listener->callback(transition, listener->base.user_data);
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
