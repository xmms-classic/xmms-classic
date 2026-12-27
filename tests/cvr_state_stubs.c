#include <gtk/gtk.h>
#include <string.h>

#include "cvr_notify_stub.h"
#include "xmms/local_actions.h"
#include "xmms/playlist.h"
#include "xmms/playlist_notify.h"
#include "xmms/widget.h"
#include "xmms/skinnedwin.h"
#include "xmms/skin.h"
#include "xmms/util_scale.h"
#include "xmms/vis.h"
#include "xmms/main.h"

Config cfg = { .save_window_position = TRUE };

gint util_to_logical(gint device_px)
{
	return device_px;
}

gdouble util_to_logical_scale(gdouble skin_scale)
{
	return skin_scale;
}

void util_set_default_window_size(GtkWindow *window, gint device_width, gint device_height)
{
	(void) window;
	(void) device_width;
	(void) device_height;
}

void widget_surface_root_origin(GtkWidget *widget, gint *x, gint *y)
{
	(void) widget;
	if (x)
		*x = 0;
	if (y)
		*y = 0;
}

void local_action_play(void) {}
void local_action_pause(void) {}
void local_action_stop(void) {}
void local_action_eject(void) {}
void local_action_playlist_prev(void) {}
void local_action_playlist_next(void) {}
void local_action_toggle_repeat(void) {}
void local_action_toggle_shuffle(void) {}

typedef struct
{
	guint id;
	PlaylistNotifyListCallback callback;
	gpointer user_data;
}
StubListListener;

typedef struct
{
	guint id;
	PlaylistNotifyMetadataCallback callback;
	gpointer user_data;
}
StubMetadataListener;

typedef struct
{
	guint id;
	PlaylistNotifyPositionCallback callback;
	gpointer user_data;
}
StubPositionListener;

typedef struct
{
	guint id;
	PlaylistNotifyStateCallback callback;
	gpointer user_data;
}
StubStateListener;

static GSList *stub_list_listeners;
static GSList *stub_metadata_listeners;
static GSList *stub_position_listeners;
static GSList *stub_state_listeners;
static guint stub_next_listener_id = 1;
static gchar *stub_playlist_file;
static gchar *stub_playlist_title;
static gboolean stub_playlist_present;

static void stub_listener_free(gpointer data)
{
	g_free(data);
}

guint playlist_notify_add_list_listener(PlaylistNotifyListCallback callback,
					gpointer user_data)
{
	StubListListener *listener;

	if (!callback)
		return 0;
	listener = g_new0(StubListListener, 1);
	listener->id = stub_next_listener_id++;
	listener->callback = callback;
	listener->user_data = user_data;
	stub_list_listeners = g_slist_append(stub_list_listeners, listener);
	return listener->id;
}

void playlist_notify_remove_list_listener(guint id)
{
	GSList *node;

	if (!id)
		return;
	for (node = stub_list_listeners; node; node = g_slist_next(node))
	{
		StubListListener *listener = node->data;

		if (listener->id != id)
			continue;
		stub_list_listeners = g_slist_delete_link(stub_list_listeners,
							  node);
		g_free(listener);
		break;
	}
}

guint playlist_notify_add_metadata_listener(
	PlaylistNotifyMetadataCallback callback, gpointer user_data)
{
	StubMetadataListener *listener;

	if (!callback)
		return 0;
	listener = g_new0(StubMetadataListener, 1);
	listener->id = stub_next_listener_id++;
	listener->callback = callback;
	listener->user_data = user_data;
	stub_metadata_listeners =
		g_slist_append(stub_metadata_listeners, listener);
	return listener->id;
}

void playlist_notify_remove_metadata_listener(guint id)
{
	GSList *node;

	if (!id)
		return;
	for (node = stub_metadata_listeners; node; node = g_slist_next(node))
	{
		StubMetadataListener *listener = node->data;

		if (listener->id != id)
			continue;
		stub_metadata_listeners =
			g_slist_delete_link(stub_metadata_listeners, node);
		g_free(listener);
		break;
	}
}

guint playlist_notify_add_position_listener(
	PlaylistNotifyPositionCallback callback, gpointer user_data)
{
	StubPositionListener *listener;

	if (!callback)
		return 0;
	listener = g_new0(StubPositionListener, 1);
	listener->id = stub_next_listener_id++;
	listener->callback = callback;
	listener->user_data = user_data;
	stub_position_listeners =
		g_slist_append(stub_position_listeners, listener);
	return listener->id;
}

void playlist_notify_remove_position_listener(guint id)
{
	GSList *node;

	if (!id)
		return;
	for (node = stub_position_listeners; node; node = g_slist_next(node))
	{
		StubPositionListener *listener = node->data;

		if (listener->id != id)
			continue;
		stub_position_listeners =
			g_slist_delete_link(stub_position_listeners, node);
		g_free(listener);
		break;
	}
}

guint playlist_notify_add_state_listener(
	PlaylistNotifyStateCallback callback, gpointer user_data)
{
	StubStateListener *listener;

	if (!callback)
		return 0;
	listener = g_new0(StubStateListener, 1);
	listener->id = stub_next_listener_id++;
	listener->callback = callback;
	listener->user_data = user_data;
	stub_state_listeners = g_slist_append(stub_state_listeners, listener);
	return listener->id;
}

void playlist_notify_remove_state_listener(guint id)
{
	GSList *node;

	if (!id)
		return;
	for (node = stub_state_listeners; node; node = g_slist_next(node))
	{
		StubStateListener *listener = node->data;

		if (listener->id != id)
			continue;
		stub_state_listeners =
			g_slist_delete_link(stub_state_listeners, node);
		g_free(listener);
		break;
	}
}

GPtrArray *playlist_snapshot_rows(void)
{
	GPtrArray *rows = g_ptr_array_new();

	if (stub_playlist_present)
	{
		PlaylistRow *row = g_new0(PlaylistRow, 1);

		row->position = 0;
		row->id = 1;
		row->filename = g_strdup(stub_playlist_file);
		row->title = g_strdup(stub_playlist_title);
		row->current = TRUE;
		g_ptr_array_add(rows, row);
	}
	return rows;
}

void playlist_rows_free(GPtrArray *rows)
{
	guint i;

	if (!rows)
		return;
	for (i = 0; i < rows->len; i++)
	{
		PlaylistRow *row = g_ptr_array_index(rows, i);

		g_free(row->filename);
		g_free(row->title);
		g_free(row);
	}
	g_ptr_array_free(rows, TRUE);
}

void cvr_test_playlist_set_current(const gchar *filename, const gchar *title)
{
	g_free(stub_playlist_file);
	g_free(stub_playlist_title);
	stub_playlist_file = g_strdup(filename);
	stub_playlist_title = g_strdup(title);
	stub_playlist_present = filename != NULL;
}

void cvr_test_playlist_clear(void)
{
	cvr_test_playlist_set_current(NULL, NULL);
}

void cvr_test_notify_reset(void)
{
	g_slist_free_full(stub_list_listeners, stub_listener_free);
	g_slist_free_full(stub_metadata_listeners, stub_listener_free);
	g_slist_free_full(stub_position_listeners, stub_listener_free);
	g_slist_free_full(stub_state_listeners, stub_listener_free);
	stub_list_listeners = NULL;
	stub_metadata_listeners = NULL;
	stub_position_listeners = NULL;
	stub_state_listeners = NULL;
	stub_next_listener_id = 1;
	cvr_test_playlist_clear();
}

guint cvr_test_listener_count_list(void)
{
	return g_slist_length(stub_list_listeners);
}

guint cvr_test_listener_count_metadata(void)
{
	return g_slist_length(stub_metadata_listeners);
}

guint cvr_test_listener_count_position(void)
{
	return g_slist_length(stub_position_listeners);
}

guint cvr_test_listener_count_state(void)
{
	return g_slist_length(stub_state_listeners);
}

void cvr_test_emit_state(gboolean shuffle, gboolean repeat, gboolean advance)
{
	PlaylistNotifyState state = { shuffle, repeat, advance };
	GSList *node;

	for (node = stub_state_listeners; node; node = g_slist_next(node))
	{
		StubStateListener *listener = node->data;

		listener->callback(&state, listener->user_data);
	}
}

void cvr_test_emit_metadata(guint64 playback_id, const gchar *filename,
			    const gchar *title)
{
	PlaylistNotifyMetadata metadata = { 0 };
	GSList *node;

	metadata.playback_id = playback_id;
	metadata.playlist_pos = 0;
	metadata.filename = filename;
	metadata.title = title;
	for (node = stub_metadata_listeners; node; node = g_slist_next(node))
	{
		StubMetadataListener *listener = node->data;

		listener->callback(&metadata, listener->user_data);
	}
}

void cvr_test_emit_metadata_clear(void)
{
	GSList *node;

	for (node = stub_metadata_listeners; node; node = g_slist_next(node))
	{
		StubMetadataListener *listener = node->data;

		listener->callback(NULL, listener->user_data);
	}
}

void cvr_test_emit_position(guint64 playback_id, gint time_ms)
{
	PlaylistNotifyPosition position = { playback_id, time_ms };
	GSList *node;

	for (node = stub_position_listeners; node; node = g_slist_next(node))
	{
		StubPositionListener *listener = node->data;

		listener->callback(&position, listener->user_data);
	}
}

void cvr_test_emit_list(void)
{
	GSList *node;

	for (node = stub_list_listeners; node; node = g_slist_next(node))
	{
		StubListListener *listener = node->data;

		listener->callback(listener->user_data);
	}
}
