/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "xmms.h"
#include "playlist_internal.h"
#include "playlist_persist.h"
#include "instance_identity.h"
#include "libxmms/xmms_paths.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define PERSIST_DEBOUNCE_US (50 * G_TIME_SPAN_MILLISECOND)

typedef struct
{
	gchar *filename;
	gchar *title;
	gint length;
} PersistEntry;

static GMutex persist_lock;
static GCond persist_cond;
static gsize persist_lock_ready;
static GThread *persist_thread;
static gboolean persist_running;
static gboolean persist_stop;
static gboolean persist_dirty;
static gboolean persist_blocked;
static gboolean persist_write_requested;
static gboolean persist_writing;
static gboolean persist_last_ok = TRUE;
static gchar *persist_error;
static gboolean persist_metadata;
static guint64 persist_generation;
G_LOCK_DEFINE_STATIC(persist_file_lock);
#ifdef XMMS_PLAYLIST_PERSIST_TEST_HOOK
static PlaylistPersistTestHook persist_test_hook;

void playlist_persist_test_set_hook(PlaylistPersistTestHook hook)
{
	persist_test_hook = hook;
}
#endif

static void persist_ensure_lock(void)
{
	if (g_once_init_enter(&persist_lock_ready))
	{
		g_mutex_init(&persist_lock);
		g_cond_init(&persist_cond);
		g_once_init_leave(&persist_lock_ready, 1);
	}
}

static void persist_entry_free(gpointer data)
{
	PersistEntry *entry = data;

	g_free(entry->filename);
	g_free(entry->title);
	g_free(entry);
}

static GPtrArray *persist_snapshot(void)
{
	GPtrArray *entries;
	GList *node;

	entries = g_ptr_array_new_with_free_func(persist_entry_free);
	PL_LOCK();
	for (node = playlist; node; node = g_list_next(node))
	{
		PlaylistEntry *entry = node->data;
		PersistEntry *copy = g_new0(PersistEntry, 1);

		copy->filename = g_strdup(entry->filename);
		copy->title = entry->title ? g_strdup(entry->title) : NULL;
		copy->length = entry->length;
		g_ptr_array_add(entries, copy);
	}
	PL_UNLOCK();
	return entries;
}

static GString *persist_format(GPtrArray *entries, gboolean is_pls,
				gboolean metadata)
{
	GString *body = g_string_new(NULL);
	guint i;

	if (is_pls)
		g_string_append_printf(body,
			"[playlist]\nNumberOfEntries=%u\n", entries->len);
	else if (metadata)
		g_string_append(body, "#EXTM3U\n");
	for (i = 0; i < entries->len; i++)
	{
		PersistEntry *entry = g_ptr_array_index(entries, i);

		if (is_pls)
			g_string_append_printf(body, "File%u=%s\n", i + 1,
					       entry->filename);
		else
		{
			if (entry->title && metadata)
				g_string_append_printf(body,
					"#EXTINF:%d,%s\n",
					entry->length > 0 ?
						entry->length / 1000 : -1,
					entry->title);
			g_string_append_printf(body, "%s\n",
					       entry->filename);
		}
	}
	return body;
}

static gboolean persist_write_atomic(const gchar *filename,
				     const GString *body)
{
	gchar *temp;
	struct stat st;
	mode_t mode = 0644;
	gint fd;
	const gchar *cursor;
	gsize remaining;
	int saved;

	if (stat(filename, &st) == 0 && S_ISREG(st.st_mode))
		mode = st.st_mode & 07777;
	temp = g_strdup_printf("%s.XXXXXX", filename);
	fd = g_mkstemp_full(temp, O_WRONLY | O_CLOEXEC, mode);
	if (fd < 0)
	{
		saved = errno;
		g_free(temp);
		errno = saved;
		return FALSE;
	}
	if (fchmod(fd, mode) != 0)
		goto fail;
	cursor = body->str;
	remaining = body->len;
	while (remaining > 0)
	{
		ssize_t written = write(fd, cursor, remaining);

		if (written < 0)
		{
			if (errno == EINTR)
				continue;
			goto fail;
		}
		if (written == 0)
		{
			errno = EIO;
			goto fail;
		}
		cursor += written;
		remaining -= (gsize) written;
	}
	if (fsync(fd) != 0)
		goto fail;
	if (close(fd) != 0)
	{
		fd = -1;
		goto fail;
	}
	fd = -1;
	if (rename(temp, filename) != 0)
		goto fail;
	g_free(temp);
	return TRUE;

fail:
	saved = errno;
	if (fd >= 0)
		close(fd);
	unlink(temp);
	g_free(temp);
	errno = saved;
	return FALSE;
}

static gboolean persist_write_playlist(const gchar *filename, gboolean is_pls,
				       gboolean metadata, guint64 generation)
{
	GPtrArray *entries = persist_snapshot();
	GString *body = persist_format(entries, is_pls, metadata);
	gboolean ok;

#ifdef XMMS_PLAYLIST_PERSIST_TEST_HOOK
	if (persist_test_hook && !persist_test_hook(generation))
	{
		errno = EIO;
		ok = FALSE;
	}
	else
#endif
		ok = persist_write_atomic(filename, body);
	g_string_free(body, TRUE);
	g_ptr_array_free(entries, TRUE);
	return ok;
}

gboolean playlist_persist_write(const gchar *filename, gboolean is_pls)
{
	gboolean metadata = playlist_persist_metadata_enabled();
	gboolean ok;

	G_LOCK(persist_file_lock);
	ok = persist_write_playlist(filename, is_pls, metadata, 0);
	G_UNLOCK(persist_file_lock);
	return ok;
}

static gboolean persist_save_default(guint64 generation, gboolean metadata)
{
	gchar *filename;
	gboolean ok;

	G_LOCK(persist_file_lock);
	g_mutex_lock(&persist_lock);
	if (persist_generation != generation)
	{
		g_mutex_unlock(&persist_lock);
		G_UNLOCK(persist_file_lock);
		return TRUE;
	}
	g_mutex_unlock(&persist_lock);
	filename = instance_identity_playlist_path();
	ok = persist_write_playlist(filename, FALSE, metadata, generation);
	g_free(filename);
	G_UNLOCK(persist_file_lock);
	return ok;
}

static gpointer persist_worker(gpointer data)
{
	(void) data;
	g_mutex_lock(&persist_lock);
	for (;;)
	{
		guint64 generation;
		gboolean metadata;
		gboolean ok;
		gint saved_errno;

		while (!persist_stop && !persist_dirty)
			g_cond_wait(&persist_cond, &persist_lock);
		if (persist_stop)
			break;
		if (persist_blocked && !persist_write_requested)
		{
			g_cond_wait(&persist_cond, &persist_lock);
			continue;
		}
		if (persist_blocked)
			persist_blocked = FALSE;
		if (!persist_write_requested)
		{
			gint64 deadline = g_get_monotonic_time() +
				PERSIST_DEBOUNCE_US;

			while (!persist_stop && persist_dirty &&
			       !persist_write_requested)
			{
				gint64 remaining = deadline -
					g_get_monotonic_time();

				if (remaining <= 0)
					break;
				g_cond_wait_until(&persist_cond,
						  &persist_lock, deadline);
			}
		}
		if (persist_stop)
			break;
		if (!persist_dirty)
			continue;
		generation = persist_generation;
		metadata = persist_metadata;
		persist_write_requested = FALSE;
		persist_writing = TRUE;
		g_mutex_unlock(&persist_lock);
		ok = persist_save_default(generation, metadata);
		saved_errno = errno;
		g_mutex_lock(&persist_lock);
		persist_writing = FALSE;
		persist_last_ok = ok;
		g_free(persist_error);
		persist_error = ok ? NULL :
			g_strdup_printf("playlist: %s",
					g_strerror(saved_errno));
		if (ok)
		{
			if (persist_generation == generation)
				persist_dirty = FALSE;
		}
		else
			persist_blocked = TRUE;
		g_cond_broadcast(&persist_cond);
	}
	g_mutex_unlock(&persist_lock);
	return NULL;
}

void playlist_persist_start(void)
{
	persist_ensure_lock();
	g_mutex_lock(&persist_lock);
	if (!persist_running)
	{
		persist_stop = FALSE;
		persist_dirty = FALSE;
		persist_blocked = FALSE;
		persist_write_requested = FALSE;
		persist_writing = FALSE;
		persist_last_ok = TRUE;
		g_free(persist_error);
		persist_error = NULL;
		persist_metadata = cfg.use_pl_metadata;
		persist_generation = 0;
		persist_running = TRUE;
		persist_thread = g_thread_new("playlist-persist",
					      persist_worker, NULL);
	}
	g_mutex_unlock(&persist_lock);
}

void playlist_persist_stop(void)
{
	GThread *thread = NULL;

	persist_ensure_lock();
	g_mutex_lock(&persist_lock);
	if (persist_running)
	{
		persist_running = FALSE;
		persist_stop = TRUE;
		persist_dirty = FALSE;
		persist_blocked = FALSE;
		persist_write_requested = FALSE;
		g_cond_broadcast(&persist_cond);
		thread = persist_thread;
		persist_thread = NULL;
	}
	g_mutex_unlock(&persist_lock);
	if (thread)
		g_thread_join(thread);
}

static void persist_schedule_locked(void)
{
	if (!persist_running)
		return;
	persist_dirty = TRUE;
	persist_generation++;
	persist_blocked = FALSE;
	g_cond_signal(&persist_cond);
}

static void persist_schedule(void)
{
	persist_ensure_lock();
	g_mutex_lock(&persist_lock);
	persist_schedule_locked();
	g_mutex_unlock(&persist_lock);
}

void playlist_persist_mark_dirty(void)
{
	persist_schedule();
}

void playlist_persist_format_changed(void)
{
	gboolean metadata = cfg.use_pl_metadata;

	persist_ensure_lock();
	g_mutex_lock(&persist_lock);
	persist_metadata = metadata;
	persist_schedule_locked();
	g_mutex_unlock(&persist_lock);
}

gboolean playlist_persist_metadata_enabled(void)
{
	gboolean metadata;

	persist_ensure_lock();
	g_mutex_lock(&persist_lock);
	metadata = persist_running ? persist_metadata : cfg.use_pl_metadata;
	g_mutex_unlock(&persist_lock);
	return metadata;
}

gboolean playlist_persist_flush(void)
{
	gboolean ok;

	persist_ensure_lock();
	g_mutex_lock(&persist_lock);
	if (!persist_running || (!persist_dirty && !persist_writing))
	{
		ok = persist_last_ok;
		g_mutex_unlock(&persist_lock);
		return ok;
	}
	persist_blocked = FALSE;
	persist_write_requested = TRUE;
	g_cond_broadcast(&persist_cond);
	while (persist_running &&
	       (persist_writing || persist_dirty) &&
	       !(persist_blocked && !persist_writing &&
		 !persist_write_requested))
		g_cond_wait(&persist_cond, &persist_lock);
	ok = persist_last_ok;
	g_mutex_unlock(&persist_lock);
	return ok;
}

void playlist_persist_begin_shutdown(void)
{
	persist_ensure_lock();
	g_mutex_lock(&persist_lock);
	if (persist_running)
	{
		persist_blocked = FALSE;
		persist_write_requested = TRUE;
		g_cond_broadcast(&persist_cond);
	}
	g_mutex_unlock(&persist_lock);
}

gboolean playlist_persist_shutdown_pending(void)
{
	gboolean pending;

	persist_ensure_lock();
	g_mutex_lock(&persist_lock);
	pending = persist_running &&
		(persist_writing || (persist_dirty && !persist_blocked));
	g_mutex_unlock(&persist_lock);
	return pending;
}

gchar *playlist_persist_shutdown_error(void)
{
	gchar *error = NULL;

	persist_ensure_lock();
	g_mutex_lock(&persist_lock);
	if (persist_running && !persist_last_ok)
		error = persist_error ? g_strdup(persist_error) :
			g_strdup("playlist: save failed");
	g_mutex_unlock(&persist_lock);
	return error;
}

void playlist_persist_shutdown_retry(void)
{
	persist_ensure_lock();
	g_mutex_lock(&persist_lock);
	if (persist_running)
	{
		persist_blocked = FALSE;
		persist_write_requested = TRUE;
		g_cond_broadcast(&persist_cond);
	}
	g_mutex_unlock(&persist_lock);
}
