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
#include <sys/stat.h>
#include <unistd.h>

#define PLAYLIST_IMPORT_BATCH_SIZE 64

struct devino {
	dev_t dev;
	ino_t ino;
};

typedef struct
{
	gint refs;
	gchar *path;
	glong pos;
	guint inserted;
	GMainContext *context;
	XmmsWork *work;
	GList *files;
	GSource *batch_source;
	gint cancelled;
} PlaylistImport;

typedef struct
{
	GList *files;
}
PlaylistImportResult;

static GMutex imports_lock;
static GList *imports;
static GList *import_pending;
static PlaylistImport *import_current;
static gint import_play_pending;

static guint devino_hash(gconstpointer key)
{
	const struct devino *d = key;
	return d->ino;
}

static int devino_compare(gconstpointer a, gconstpointer b)
{
	const struct devino *da = a, *db = b;
	return da->dev == db->dev && da->ino == db->ino;
}

static gboolean devino_destroy(gpointer key, gpointer value, gpointer data)
{
	(void) value;
	(void) data;
	g_free(key);
	return TRUE;
}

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

static GList *playlist_dir_find_files(char *path, GHashTable *htab,
				      PlaylistImport *import,
				      GCancellable *cancellable)
{
	DIR *dir;
	struct dirent *dirent;
	struct stat statbuf;
	char *temp;
	GList *list = NULL, *ilist;
	struct devino *devino;

	if (import_cancelled(import, cancellable))
		return NULL;
	if (stat(path, &statbuf) < 0)
		return NULL;
	if (!S_ISDIR(statbuf.st_mode))
		return NULL;

	devino = g_malloc(sizeof (*devino));
	devino->dev = statbuf.st_dev;
	devino->ino = statbuf.st_ino;
	if (g_hash_table_lookup(htab, devino))
	{
		g_free(devino);
		return NULL;
	}
	g_hash_table_insert(htab, devino, GINT_TO_POINTER(1));

	if (path[strlen(path) - 1] != '/')
		temp = g_strconcat(path, "/", NULL);
	else
		temp = g_strdup(path);

	if ((ilist = input_scan_dir(temp)) != NULL)
	{
		GList *node;

		for (node = ilist; node; node = g_list_next(node))
		{
			char *name = g_strconcat(temp, node->data, NULL);

			list = g_list_prepend(list, name);
			g_free(node->data);
		}
		g_list_free(ilist);
		g_free(temp);
		if (import_cancelled(import, cancellable))
		{
			file_list_free(list);
			return NULL;
		}
		return list;
	}

	if ((dir = opendir(path)) == NULL)
	{
		g_free(temp);
		return NULL;
	}

	while ((dirent = readdir(dir)) != NULL)
	{
		char *filename;

		if (import_cancelled(import, cancellable))
			break;
		if (dirent->d_name[0] == '.')
			continue;
		filename = g_strconcat(temp, dirent->d_name, NULL);
		if (stat(filename, &statbuf) < 0)
		{
			g_free(filename);
			continue;
		}
		if (S_ISDIR(statbuf.st_mode))
		{
			GList *sub;

			sub = playlist_dir_find_files(filename, htab, import,
						      cancellable);
			g_free(filename);
			list = g_list_concat(list, sub);
			if (import_cancelled(import, cancellable))
				break;
		}
		else if (input_check_file(filename))
			list = g_list_prepend(list, filename);
		else
			g_free(filename);
	}
	closedir(dir);
	g_free(temp);
	if (import_cancelled(import, cancellable))
	{
		file_list_free(list);
		return NULL;
	}
	return list;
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
	import->batch_source = NULL;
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
		g_atomic_int_set(&import_play_pending, FALSE);
	g_mutex_unlock(&imports_lock);
	if (removed)
		playlist_import_unref(import);
	if (next)
		playlist_import_start_next();
}

static void playlist_import_schedule_batch(PlaylistImport *import);

static gboolean playlist_import_batch(gpointer data)
{
	PlaylistImport *import = data;
	GList *node, *chunk = NULL, *last = NULL;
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
		if (import->pos < 0)
			playlist = g_list_concat(playlist, chunk);
		else
		{
			GList *at = g_list_nth(playlist,
				(guint) (import->pos + import->inserted));
			GList *chunk_last = g_list_last(chunk);

			if (!at)
				playlist = g_list_concat(playlist, chunk);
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
			import->inserted += count;
		}
		__playlist_generate_shuffle_list();
		PL_UNLOCK();

		playlist_persist_mark_dirty();
		playlist_request_info_scan();
		playlist_notify_list();
		if (g_atomic_int_compare_and_exchange(&import_play_pending,
						      TRUE, FALSE))
			playlist_play();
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
	import->batch_source = source;
	g_source_attach(source, import->context);
	g_source_unref(source);
}

static void playlist_import_result_free(gpointer data)
{
	PlaylistImportResult *result = data;
	if (!result)
		return;
	file_list_free(result->files);
	g_free(result);
}

static void playlist_import_done(gpointer data, gpointer user_data)
{
	PlaylistImportResult *result = data;
	PlaylistImport *import = user_data;
	XmmsWork *work = import->work;
	import->work = NULL;
	if (work)
		xmms_work_free(work);
	if (import_cancelled(import, NULL) || !result || !result->files)
	{
		playlist_import_finish(import);
		return;
	}
	import->files = result->files;
	result->files = NULL;
	playlist_import_schedule_batch(import);
}

static gpointer playlist_import_run(gpointer data, GCancellable *cancellable)
{
	PlaylistImport *import = data;
	GHashTable *htab;
	GList *list;
	PlaylistImportResult *result;
	if (import_cancelled(import, cancellable))
		return NULL;
	htab = g_hash_table_new(devino_hash, devino_compare);
	list = playlist_dir_find_files(import->path, htab, import,
				       cancellable);
	g_hash_table_foreach_remove(htab, devino_destroy, NULL);
	g_hash_table_destroy(htab);
	if (import_cancelled(import, cancellable))
	{
		file_list_free(list);
		return NULL;
	}
	result = g_new0(PlaylistImportResult, 1);
	result->files = g_list_sort(list, playlist_sort_str_by_path_cmpfunc);
	return result;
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
				  playlist_import_result_free,
				  playlist_import_done, import,
				  playlist_import_unref, NULL))
		return;

	import->work = NULL;
	xmms_work_free(work);
	g_mutex_lock(&imports_lock);
	if (import_current == import)
		import_current = NULL;
	imports = g_list_remove(imports, import);
	if (!imports)
		g_atomic_int_set(&import_play_pending, FALSE);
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
	GHashTable *htab;
	if (background)
	{
		playlist_import_start(path, pos);
		return 0;
	}
	htab = g_hash_table_new(devino_hash, devino_compare);
	list = playlist_dir_find_files(path, htab, NULL, NULL);
	g_hash_table_foreach_remove(htab, devino_destroy, NULL);
	g_hash_table_destroy(htab);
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
	g_atomic_int_set(&import_play_pending, FALSE);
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
		g_atomic_int_set(&import_play_pending, TRUE);
	g_mutex_unlock(&imports_lock);
}
