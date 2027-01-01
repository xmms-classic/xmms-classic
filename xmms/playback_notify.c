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

typedef enum
{
	LISTENER_LIST,
	LISTENER_METADATA,
	LISTENER_POSITION,
	LISTENER_STATE,
	LISTENER_TRANSITION,
	LISTENER_KIND_COUNT
}
ListenerKind;

typedef union
{
	PlaylistNotifyListCallback list;
	PlaylistNotifyMetadataCallback metadata;
	PlaylistNotifyPositionCallback position;
	PlaylistNotifyStateCallback state;
	PlaylistNotifyTransitionCallback transition;
}
ListenerCallback;

typedef struct
{
	guint id;
	gpointer user_data;
	ListenerCallback callback;
}
Listener;

typedef struct
{
	gint ref_count;
	guint count;
	Listener entries[];
}
ListenerSnapshot;

typedef struct
{
	GSList *listeners;
	ListenerSnapshot *snapshot;
}
ListenerRegistry;

static ListenerRegistry listener_registries[LISTENER_KIND_COUNT];
static guint next_listener_id = 1;
static gint viewport_first, viewport_count;

static GMutex state_mutex;
static PlaylistNotifyState pending_state;
static guint state_idle;

static void rebuild_snapshot_locked(ListenerRegistry *registry)
{
	ListenerSnapshot *old = registry->snapshot;
	ListenerSnapshot *snapshot = NULL;
	GSList *node;
	guint count = g_slist_length(registry->listeners), i = 0;

	if (count)
	{
		snapshot = g_malloc(sizeof(ListenerSnapshot) +
				    count * sizeof(Listener));
		snapshot->ref_count = 1;
		snapshot->count = count;
		for (node = registry->listeners; node;
		     node = g_slist_next(node))
			snapshot->entries[i++] = *(Listener *)node->data;
	}
	registry->snapshot = snapshot;
	if (old && g_atomic_int_dec_and_test(&old->ref_count))
		g_free(old);
}

static ListenerSnapshot *listener_snapshot_ref(ListenerKind kind)
{
	ListenerSnapshot *snapshot;

	g_mutex_lock(&listener_mutex);
	snapshot = listener_registries[kind].snapshot;
	if (snapshot)
		g_atomic_int_inc(&snapshot->ref_count);
	g_mutex_unlock(&listener_mutex);
	return snapshot;
}

static void listener_snapshot_unref(ListenerSnapshot *snapshot)
{
	if (snapshot && g_atomic_int_dec_and_test(&snapshot->ref_count))
		g_free(snapshot);
}

static guint register_listener(ListenerKind kind, gpointer user_data,
			       ListenerCallback callback)
{
	ListenerRegistry *registry = &listener_registries[kind];
	Listener *listener;
	guint id;

	listener = g_new(Listener, 1);
	listener->user_data = user_data;
	listener->callback = callback;
	g_mutex_lock(&listener_mutex);
	listener->id = next_listener_id++;
	id = listener->id;
	registry->listeners = g_slist_append(registry->listeners, listener);
	rebuild_snapshot_locked(registry);
	g_mutex_unlock(&listener_mutex);
	return id;
}

static void unregister_listener(ListenerKind kind, guint id)
{
	ListenerRegistry *registry = &listener_registries[kind];
	GSList *node;

	if (!id)
		return;
	g_mutex_lock(&listener_mutex);
	for (node = registry->listeners; node; node = g_slist_next(node))
	{
		Listener *listener = node->data;

		if (listener->id != id)
			continue;
		registry->listeners = g_slist_delete_link(registry->listeners,
							  node);
		g_free(listener);
		rebuild_snapshot_locked(registry);
		break;
	}
	g_mutex_unlock(&listener_mutex);
}

guint playlist_notify_add_list_listener(PlaylistNotifyListCallback callback,
					gpointer user_data)
{
	ListenerCallback cb = { .list = callback };

	if (!callback)
		return 0;
	return register_listener(LISTENER_LIST, user_data, cb);
}

void playlist_notify_remove_list_listener(guint id)
{
	unregister_listener(LISTENER_LIST, id);
}

guint playlist_notify_add_metadata_listener(
	PlaylistNotifyMetadataCallback callback, gpointer user_data)
{
	ListenerCallback cb = { .metadata = callback };

	if (!callback)
		return 0;
	return register_listener(LISTENER_METADATA, user_data, cb);
}

void playlist_notify_remove_metadata_listener(guint id)
{
	unregister_listener(LISTENER_METADATA, id);
}

guint playlist_notify_add_position_listener(
	PlaylistNotifyPositionCallback callback, gpointer user_data)
{
	ListenerCallback cb = { .position = callback };

	if (!callback)
		return 0;
	return register_listener(LISTENER_POSITION, user_data, cb);
}

void playlist_notify_remove_position_listener(guint id)
{
	unregister_listener(LISTENER_POSITION, id);
}

guint playlist_notify_add_state_listener(
	PlaylistNotifyStateCallback callback, gpointer user_data)
{
	ListenerCallback cb = { .state = callback };

	if (!callback)
		return 0;
	return register_listener(LISTENER_STATE, user_data, cb);
}

void playlist_notify_remove_state_listener(guint id)
{
	unregister_listener(LISTENER_STATE, id);
}

guint playlist_notify_add_transition_listener(
	PlaylistNotifyTransitionCallback callback, gpointer user_data)
{
	ListenerCallback cb = { .transition = callback };

	if (!callback)
		return 0;
	return register_listener(LISTENER_TRANSITION, user_data, cb);
}

void playlist_notify_remove_transition_listener(guint id)
{
	unregister_listener(LISTENER_TRANSITION, id);
}

void playback_notify_dispatch_list(void)
{
	ListenerSnapshot *snapshot = listener_snapshot_ref(LISTENER_LIST);
	guint i;

	for (i = 0; snapshot && i < snapshot->count; i++)
	{
		Listener *listener = &snapshot->entries[i];

		listener->callback.list(listener->user_data);
	}
	listener_snapshot_unref(snapshot);
}

void playback_notify_dispatch_metadata(
	const PlaylistNotifyMetadata *metadata)
{
	ListenerSnapshot *snapshot = listener_snapshot_ref(LISTENER_METADATA);
	guint i;

	for (i = 0; snapshot && i < snapshot->count; i++)
	{
		Listener *listener = &snapshot->entries[i];

		listener->callback.metadata(metadata, listener->user_data);
	}
	listener_snapshot_unref(snapshot);
}

void playback_notify_dispatch_position(
	const PlaylistNotifyPosition *position)
{
	ListenerSnapshot *snapshot = listener_snapshot_ref(LISTENER_POSITION);
	guint i;

	for (i = 0; snapshot && i < snapshot->count; i++)
	{
		Listener *listener = &snapshot->entries[i];

		listener->callback.position(position, listener->user_data);
	}
	listener_snapshot_unref(snapshot);
}

gconstpointer playback_notify_position_listener_snapshot(void)
{
	gconstpointer snapshot;

	g_mutex_lock(&listener_mutex);
	snapshot = listener_registries[LISTENER_POSITION].snapshot;
	g_mutex_unlock(&listener_mutex);
	return snapshot;
}

void playback_notify_dispatch_state(const PlaylistNotifyState *state)
{
	ListenerSnapshot *snapshot = listener_snapshot_ref(LISTENER_STATE);
	guint i;

	for (i = 0; snapshot && i < snapshot->count; i++)
	{
		Listener *listener = &snapshot->entries[i];

		listener->callback.state(state, listener->user_data);
	}
	listener_snapshot_unref(snapshot);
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
	ListenerSnapshot *snapshot =
		listener_snapshot_ref(LISTENER_TRANSITION);
	guint i;

	for (i = 0; snapshot && i < snapshot->count; i++)
	{
		Listener *listener = &snapshot->entries[i];

		listener->callback.transition(transition,
					      listener->user_data);
	}
	listener_snapshot_unref(snapshot);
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
