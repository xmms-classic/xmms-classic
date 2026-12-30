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
#include "xmms.h"
#include "playlist_internal.h"
#include "libxmms/work.h"

#define PLAYLIST_IMPORT_BATCH_SIZE 64

enum
{
	IMPORT_PLAY_NONE,
	IMPORT_PLAY_NORMAL,
	IMPORT_PLAY_IMPORTED
};

typedef struct
{
	gint refs;
	gchar *path;
	glong pos;
	guint64 anchor_id;
	guint64 last_inserted_id;
	GMainContext *context;
	XmmsWork *work;
	GList *files;
	gint cancelled;
} PlaylistImport;

static GMutex imports_lock;
static GList *imports;
static GList *import_pending;
static PlaylistImport *import_current;
static gint import_play_mode;

static gboolean import_cancelled(PlaylistImport *import,
				 GCancellable *cancellable)
{
	return (import && g_atomic_int_get(&import->cancelled)) ||
		(cancellable && g_cancellable_is_cancelled(cancellable));
}

static void file_list_free(GList *list)
{
	g_list_free_full(list, g_free);
}

static void playlist_import_ref(PlaylistImport *import)
{
	g_atomic_int_inc(&import->refs);
}

static void playlist_import_unref(gpointer data)
{
	PlaylistImport *import = data;
	if (!g_atomic_int_dec_and_test(&import->refs))
		return;
	if (import->work)
		xmms_work_free(import->work);
	file_list_free(import->files);
	g_main_context_unref(import->context);
	g_free(import->path);
	g_free(import);
}

static void playlist_import_start_next(void);

static void playlist_import_finish(PlaylistImport *import)
{
	GList *node;
	gboolean removed = FALSE;
	gboolean next = FALSE;
	file_list_free(import->files);
	import->files = NULL;
	g_mutex_lock(&imports_lock);
	if (import_current == import)
	{
		import_current = NULL;
		next = TRUE;
	}
	node = g_list_find(imports, import);
	if (node)
	{
		imports = g_list_delete_link(imports, node);
		removed = TRUE;
	}
	if (!imports)
		g_atomic_int_set(&import_play_mode, IMPORT_PLAY_NONE);
	g_mutex_unlock(&imports_lock);
	if (removed)
		playlist_import_unref(import);
	if (next)
		playlist_import_start_next();
}

static void playlist_import_schedule_batch(PlaylistImport *import);

static GList *find_entry_node_locked(guint64 id)
{
	if (!id)
		return NULL;
	for (GList *node = playlist; node; node = g_list_next(node))
	{
		PlaylistEntry *entry = node->data;

		if (playlist_entry_id_locked(entry) == id)
			return node;
	}
	return NULL;
}

static void insert_chunk_locked(PlaylistImport *import, GList *chunk)
{
	GList *chunk_last = g_list_last(chunk);
	GList *at = NULL;
	gboolean after = FALSE;

	if (import->pos >= 0)
	{
		at = find_entry_node_locked(import->anchor_id);
		if (!at)
		{
			at = find_entry_node_locked(import->last_inserted_id);
			after = at != NULL;
		}
		if (!at)
			at = g_list_nth(playlist, (guint) import->pos);
	}
	if (!at)
		playlist = g_list_concat(playlist, chunk);
	else if (after)
	{
		GList *next = at->next;

		at->next = chunk;
		chunk->prev = at;
		chunk_last->next = next;
		if (next)
			next->prev = chunk_last;
	}
	else
	{
		GList *prev = at->prev;

		chunk->prev = prev;
		chunk_last->next = at;
		at->prev = chunk_last;
		if (prev)
			prev->next = chunk;
		else
			playlist = chunk;
	}
	import->last_inserted_id = playlist_entry_id_locked(chunk_last->data);
}

static gboolean playlist_import_batch(gpointer data)
{
	PlaylistImport *import = data;
	GList *node, *chunk = NULL, *last = NULL;
	guint64 first_new_id = 0;
	guint count = 0;
	if (import_cancelled(import, NULL))
	{
		playlist_import_finish(import);
		return G_SOURCE_REMOVE;
	}

	for (node = import->files; node &&
	     count < PLAYLIST_IMPORT_BATCH_SIZE; node = g_list_next(node))
	{
		PlaylistEntry *entry = g_new0(PlaylistEntry, 1);

		entry->filename = node->data;
		entry->length = -1;
		chunk = g_list_append(chunk, entry);
		count++;
	}
	if (count)
	{
		GList *rest = node;

		last = g_list_nth(import->files, count - 1);
		last->next = NULL;
		if (rest)
			rest->prev = NULL;
		g_list_free(import->files);
		import->files = rest;

		PL_LOCK();
		for (GList *item = chunk; item; item = g_list_next(item))
			playlist_entry_id_locked(item->data);
		first_new_id = playlist_entry_id_locked(chunk->data);
		insert_chunk_locked(import, chunk);
		__playlist_generate_shuffle_list();
		PL_UNLOCK();

		playlist_persist_mark_dirty();
		playlist_request_info_scan();
		playlist_notify_list();
		if (g_atomic_int_compare_and_exchange(&import_play_mode,
						      IMPORT_PLAY_NORMAL,
						      IMPORT_PLAY_NONE))
			playlist_play();
		else if (g_atomic_int_compare_and_exchange(&import_play_mode,
							   IMPORT_PLAY_IMPORTED,
							   IMPORT_PLAY_NONE))
		{
			PL_LOCK();
			{
				GList *target =
					find_entry_node_locked(first_new_id);

				if (target)
					playlist_set_current_locked(
						target->data);
			}
			PL_UNLOCK();
			playlist_play();
		}
	}

	if (import_cancelled(import, NULL) || !import->files)
	{
		playlist_import_finish(import);
		return G_SOURCE_REMOVE;
	}
	playlist_import_schedule_batch(import);
	return G_SOURCE_REMOVE;
}

static void playlist_import_schedule_batch(PlaylistImport *import)
{
	GSource *source = g_idle_source_new();
	g_source_set_priority(source, G_PRIORITY_LOW);
	playlist_import_ref(import);
	g_source_set_callback(source, playlist_import_batch, import,
			      playlist_import_unref);
	g_source_attach(source, import->context);
	g_source_unref(source);
}

static void playlist_import_done(gpointer data, gpointer user_data)
{
	PlaylistImport *import = user_data;
	XmmsWork *work = import->work;

	(void) data;
	import->work = NULL;
	if (work)
		xmms_work_free(work);
	if (import_cancelled(import, NULL) || !import->files)
	{
		playlist_import_finish(import);
		return;
	}
	playlist_import_schedule_batch(import);
}

static gpointer playlist_import_run(gpointer data, GCancellable *cancellable)
{
	PlaylistImport *import = data;
	GList *list;
	if (import_cancelled(import, cancellable))
		return NULL;
	list = playlist_dir_collect_files(import->path, &import->cancelled,
					  cancellable);
	if (import_cancelled(import, cancellable))
	{
		file_list_free(list);
		return NULL;
	}
	import->files = g_list_sort(list, playlist_sort_str_by_path_cmpfunc);
	return NULL;
}

static void playlist_import_start_next(void)
{
	PlaylistImport *import = NULL;
	XmmsWork *work;
	g_mutex_lock(&imports_lock);
	if (!import_current && import_pending)
	{
		GList *link = import_pending;

		import = link->data;
		import_pending = g_list_delete_link(import_pending, link);
		import_current = import;
	}
	g_mutex_unlock(&imports_lock);
	if (!import)
		return;

	work = xmms_work_new(import->context);
	import->work = work;
	playlist_import_ref(import);
	playlist_import_ref(import);
	if (xmms_work_submit_bulk(work, "playlist.import",
				  playlist_import_run, import,
				  playlist_import_unref,
				  NULL, playlist_import_done, import,
				  playlist_import_unref, NULL))
		return;

	import->work = NULL;
	xmms_work_free(work);
	g_mutex_lock(&imports_lock);
	if (import_current == import)
		import_current = NULL;
	imports = g_list_remove(imports, import);
	if (!imports)
		g_atomic_int_set(&import_play_mode, IMPORT_PLAY_NONE);
	g_mutex_unlock(&imports_lock);
	playlist_import_unref(import);
	playlist_import_unref(import);
	playlist_import_unref(import);
	playlist_import_start_next();
}

static gboolean playlist_import_start(char *path, long pos)
{
	PlaylistImport *import;

	if (!path)
		return FALSE;
	import = g_new0(PlaylistImport, 1);
	import->refs = 1;
	import->path = g_strdup(path);
	import->pos = pos;
	if (pos >= 0)
	{
		PL_LOCK();
		{
			GList *node = g_list_nth(playlist, (guint) pos);

			if (node)
				import->anchor_id =
					playlist_entry_id_locked(node->data);
		}
		PL_UNLOCK();
	}
	import->context = g_main_context_ref_thread_default();
	g_mutex_lock(&imports_lock);
	imports = g_list_prepend(imports, import);
	import_pending = g_list_append(import_pending, import);
	g_mutex_unlock(&imports_lock);
	playlist_import_start_next();
	return TRUE;
}

guint playlist_ins_dir(char *path, long pos, gboolean background)
{
	guint entries = 0;
	GList *list, *node;
	if (background)
	{
		playlist_import_start(path, pos);
		return 0;
	}
	list = playlist_dir_collect_files(path, NULL, NULL);
	list = g_list_sort(list, playlist_sort_str_by_path_cmpfunc);
	node = list;
	while (node)
	{
		__playlist_ins(node->data, pos);
		entries++;
		if (pos >= 0)
			pos++;
		g_free(node->data);
		node = g_list_next(node);
	}
	g_list_free(list);
	playlist_generate_shuffle_list();
	playlist_notify_list();
	return entries;
}

void playlist_import_cancel_all(void)
{
	GList *list, *node;
	g_mutex_lock(&imports_lock);
	list = imports;
	imports = NULL;
	import_current = NULL;
	g_list_free(import_pending);
	import_pending = NULL;
	g_atomic_int_set(&import_play_mode, IMPORT_PLAY_NONE);
	for (node = list; node; node = node->next)
		g_atomic_int_set(&((PlaylistImport *) node->data)->cancelled,
				 TRUE);
	g_mutex_unlock(&imports_lock);
	for (node = list; node; node = node->next)
		playlist_import_unref(node->data);
	g_list_free(list);
}

void playlist_import_play_when_ready(void)
{
	g_mutex_lock(&imports_lock);
	if (imports)
		g_atomic_int_set(&import_play_mode, IMPORT_PLAY_NORMAL);
	g_mutex_unlock(&imports_lock);
}

void playlist_import_continue_after_eof(void)
{
	g_mutex_lock(&imports_lock);
	if (imports)
		g_atomic_int_set(&import_play_mode, IMPORT_PLAY_IMPORTED);
	g_mutex_unlock(&imports_lock);
}

void playlist_import_cancel_deferred_play(void)
{
	g_mutex_lock(&imports_lock);
	g_atomic_int_set(&import_play_mode, IMPORT_PLAY_NONE);
	g_mutex_unlock(&imports_lock);
}
