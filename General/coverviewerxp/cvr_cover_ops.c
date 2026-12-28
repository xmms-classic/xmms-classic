/*
 * CoverViewerXP plugin for XMMS Classic
 * Copyright (C) 2026 XMMS Classic contributors
 * Based on XMMS CoverViewerXP by Eric "Caligari" Villani (2003-2004)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "cvr_covers.h"
#include "cvr_paths.h"
#include "cvr_load.h"

#include <glib/gstdio.h>
#include <string.h>

static gchar *file_extension(const gchar *path)
{
	gchar *base = g_path_get_basename(path);
	const gchar *dot = strrchr(base, '.');
	gchar *ext;
	gsize i;

	if (!dot || dot[1] == '\0')
		ext = g_strdup(".jpg");
	else
	{
		ext = g_strdup(dot);
		for (i = 0; ext[i]; i++)
			ext[i] = g_ascii_tolower(ext[i]);
	}
	g_free(base);
	return ext;
}

static gchar *unique_destination(const gchar *dir, const gchar *stem,
				 const gchar *ext)
{
	gchar *name = g_strdup_printf("%s%s", stem, ext);
	gchar *path = g_build_filename(dir, name, NULL);
	guint counter = 1;

	g_free(name);
	while (g_file_test(path, G_FILE_TEST_EXISTS))
	{
		gchar *numbered = g_strdup_printf("%s-%u%s", stem, counter++, ext);
		g_free(path);
		path = g_build_filename(dir, numbered, NULL);
		g_free(numbered);
	}
	return path;
}

gchar *cvr_cover_add_from_file(const CvrConfig *cfg, const CvrTrackInfo *info,
			       const gchar *source_path, GError **error)
{
	GdkPixbuf *pixbuf;
	gchar *contents = NULL;
	gsize length = 0;
	gchar *artist, *album, *stem, *dest;
	gchar *ext;

	if (!cfg || !source_path || !g_file_test(source_path, G_FILE_TEST_IS_REGULAR))
	{
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
			    "Cover source does not exist");
		return NULL;
	}
	pixbuf = cvr_pixbuf_from_file(source_path);
	if (!pixbuf)
	{
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
			    "Cover source is not a valid image");
		return NULL;
	}
	g_object_unref(pixbuf);
	if (!cvr_ensure_dir(cfg->cover_directory))
	{
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
			    "Could not create cover directory");
		return NULL;
	}
	if (!g_file_get_contents(source_path, &contents, &length, error))
		return NULL;
	artist = cvr_sanitize_component(info && info->artist ? info->artist : "unknown");
	album = cvr_sanitize_component(info && info->album ? info->album :
				       (info && info->title ? info->title : "cover"));
	stem = g_strdup_printf("%s - %s", artist, album);
	ext = file_extension(source_path);
	dest = unique_destination(cfg->cover_directory, stem, ext);
	g_free(ext);
	if (!g_file_set_contents(dest, contents, (gssize) length, error))
	{
		g_free(dest);
		dest = NULL;
	}
	g_free(stem);
	g_free(album);
	g_free(artist);
	g_free(contents);
	return dest;
}

gboolean cvr_cover_remove(const gchar *path, GError **error)
{
	if (!path || !*path || !g_file_test(path, G_FILE_TEST_IS_REGULAR))
	{
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_NOT_FOUND,
			    "Cover file does not exist");
		return FALSE;
	}
	if (g_remove(path) != 0)
	{
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
			    "Could not remove cover file");
		return FALSE;
	}
	return TRUE;
}

gboolean cvr_save_folder_icon(const gchar *image_path, const gchar *album_dir,
			      GError **error)
{
	GdkPixbuf *pixbuf;
	gchar *icon_path, *directory_path;
	const gchar *directory_text = "[Desktop Entry]\nIcon=./cover.png\n";
	gboolean ok;

	if (!image_path || !album_dir || !*album_dir)
	{
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_ARGUMENT,
			    "No album directory available");
		return FALSE;
	}
	if (!cvr_ensure_dir(album_dir))
	{
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_FAILED,
			    "Could not create album directory");
		return FALSE;
	}
	pixbuf = cvr_pixbuf_from_file(image_path);
	if (!pixbuf)
	{
		g_set_error(error, G_IO_ERROR, G_IO_ERROR_INVALID_DATA,
			    "Cover source is not a valid image");
		return FALSE;
	}
	icon_path = g_build_filename(album_dir, "cover.png", NULL);
	ok = gdk_pixbuf_save(pixbuf, icon_path, "png", error, NULL);
	g_object_unref(pixbuf);
	if (!ok)
	{
		g_free(icon_path);
		return FALSE;
	}
	directory_path = g_build_filename(album_dir, ".directory", NULL);
	ok = g_file_set_contents(directory_path, directory_text, -1, error);
	g_free(directory_path);
	g_free(icon_path);
	return ok;
}

CvrTrackInfo *cvr_load_info_copy(const CvrTrackInfo *src)
{
	CvrTrackInfo *dst;

	if (!src)
		return NULL;
	dst = cvr_track_info_new();
	dst->title = g_strdup(src->title);
	dst->artist = g_strdup(src->artist);
	dst->album = g_strdup(src->album);
	dst->track = g_strdup(src->track);
	dst->year = g_strdup(src->year);
	dst->album_artist = g_strdup(src->album_artist);
	dst->disc = g_strdup(src->disc);
	dst->composer = g_strdup(src->composer);
	if (src->cover)
		dst->cover = g_bytes_ref(src->cover);
	return dst;
}

void cvr_load_job_free(CvrLoadJob *job)
{
	if (!job)
		return;
	g_free(job->file);
	g_free(job->title);
	g_free(job->cover_dir);
	g_free(job->keywords);
	g_free(job->empty_picture);
	g_free(job->cover_path);
	if (job->embedded_cover)
		g_bytes_unref(job->embedded_cover);
	cvr_track_info_free(job->info);
	g_free(job);
}

void cvr_load_result_free(CvrLoadResult *result)
{
	if (!result)
		return;
	cvr_track_info_free(result->info);
	cvr_cover_list_free(result->covers);
	g_free(result->lyrics_path);
	cvr_lrc_free(result->lrc);
	g_clear_object(&result->cover_pixbuf);
	g_free(result);
}

static gint cover_max_edge(const CvrState *st)
{
	gint base = MAX(st->cfg.window_width, st->cfg.window_height);
	gint edge = base * cvr_window_skin_scale((CvrState *) st) * 2;

	if (edge < 256)
		edge = 256;
	if (edge > 2048)
		edge = 2048;
	return edge;
}

static CvrLoadJob *new_job(CvrState *st, CvrLoadKind kind)
{
	CvrLoadJob *job = g_new0(CvrLoadJob, 1);

	job->kind = kind;
	job->file = g_strdup(st->current_file);
	job->cover_dir = g_strdup(st->cfg.cover_directory);
	job->keywords = g_strdup(st->cfg.cover_keywords);
	job->empty_picture = g_strdup(st->cfg.empty_picture);
	job->max_edge = cover_max_edge(st);
	return job;
}

void cvr_load_submit_track(CvrState *st)
{
	CvrLoadJob *job;

	if (!st)
		return;
	job = new_job(st, CVR_LOAD_TRACK);
	job->title = g_strdup(st->current_title);
	cvr_load_enqueue(st, job);
}

void cvr_load_submit_covers(CvrState *st, gboolean reload_lyrics)
{
	CvrLoadJob *job;

	if (!st)
		return;
	job = new_job(st, CVR_LOAD_COVERS);
	job->info = cvr_load_info_copy(st->info);
	job->cover_index = st->cover_index;
	job->reload_lyrics = reload_lyrics;
	cvr_load_enqueue(st, job);
}

void cvr_load_submit_cover(CvrState *st)
{
	CvrLoadJob *job;
	guint count;

	if (!st)
		return;
	job = new_job(st, CVR_LOAD_COVER);
	count = st->covers ? st->covers->paths->len : 0;
	job->cover_index = st->cover_index;
	job->cover_count = count;
	job->has_embedded = st->info && st->info->cover;
	if (st->cover_index < count)
		job->cover_path = g_strdup(
			g_ptr_array_index(st->covers->paths, st->cover_index));
	if (job->has_embedded)
		job->embedded_cover = g_bytes_ref(st->info->cover);
	cvr_load_enqueue(st, job);
}

void cvr_load_submit_lyrics(CvrState *st)
{
	CvrLoadJob *job;

	if (!st)
		return;
	job = new_job(st, CVR_LOAD_LYRICS);
	job->info = cvr_load_info_copy(st->info);
	cvr_load_enqueue(st, job);
}

typedef struct
{
	CvrLoader *loader;
	CvrLoadResult *result;
} CvrLoadDelivery;

static GMutex load_hook_lock;
static CvrLoadTestHook load_test_hook;
static gpointer load_test_hook_data;

void cvr_load_set_test_hook(CvrLoadTestHook hook, gpointer data)
{
	g_mutex_lock(&load_hook_lock);
	load_test_hook = hook;
	load_test_hook_data = data;
	g_mutex_unlock(&load_hook_lock);
}

static CvrLoader *loader_ref(CvrLoader *loader)
{
	g_atomic_int_inc(&loader->refs);
	return loader;
}

static void loader_unref(CvrLoader *loader)
{
	if (!loader)
		return;
	if (!g_atomic_int_dec_and_test(&loader->refs))
		return;
	g_mutex_clear(&loader->lock);
	g_cond_clear(&loader->cond);
	g_clear_pointer(&loader->context, g_main_context_unref);
	g_free(loader);
}

static gboolean deliver_load_result(gpointer data)
{
	CvrLoadDelivery *delivery = data;
	CvrLoader *loader = delivery->loader;
	CvrState *st = NULL;
	gboolean apply = FALSE;

	g_mutex_lock(&loader->lock);
	if (!loader->destroyed && loader->st && delivery->result &&
	    delivery->result->generation == loader->latest_generation)
	{
		st = loader->st;
		apply = TRUE;
	}
	g_mutex_unlock(&loader->lock);
	if (apply)
		cvr_load_apply_result(st, delivery->result);
	cvr_load_result_free(delivery->result);
	g_mutex_lock(&loader->lock);
	loader->deliveries--;
	g_cond_broadcast(&loader->cond);
	g_mutex_unlock(&loader->lock);
	g_free(delivery);
	loader_unref(loader);
	return G_SOURCE_REMOVE;
}

static void queue_load_delivery(CvrLoader *loader, CvrLoadDelivery *delivery)
{
	GSource *source = g_idle_source_new();

	g_source_set_callback(source, deliver_load_result, delivery, NULL);
	g_source_attach(source, loader->context);
	g_source_unref(source);
}

static gpointer load_worker(gpointer data)
{
	CvrLoader *loader = data;

	for (;;)
	{
		CvrLoadJob *job;
		CvrLoadResult *result;
		CvrLoadDelivery *delivery = NULL;
		GCancellable *cancel;
		CvrLoadTestHook hook;
		gpointer hook_data;
		gboolean stale;

		g_mutex_lock(&loader->lock);
		while (!loader->stop && !loader->pending)
			g_cond_wait(&loader->cond, &loader->lock);
		if (loader->stop)
		{
			g_mutex_unlock(&loader->lock);
			break;
		}
		job = loader->pending;
		loader->pending = NULL;
		g_clear_object(&loader->active_cancel);
		loader->active_cancel = g_cancellable_new();
		cancel = g_object_ref(loader->active_cancel);
		loader->running = TRUE;
		g_mutex_unlock(&loader->lock);

		g_mutex_lock(&load_hook_lock);
		hook = load_test_hook;
		hook_data = load_test_hook_data;
		g_mutex_unlock(&load_hook_lock);
		if (hook)
			hook(job->generation, hook_data);
		result = g_cancellable_is_cancelled(cancel) ? NULL :
			cvr_load_run_job(job, cancel);

		g_mutex_lock(&loader->lock);
		stale = loader->destroyed || loader->stop ||
			g_cancellable_is_cancelled(cancel) || !result ||
			job->generation != loader->latest_generation;
		loader->running = FALSE;
		if (!stale)
		{
			delivery = g_new0(CvrLoadDelivery, 1);
			delivery->loader = loader_ref(loader);
			delivery->result = result;
			loader->deliveries++;
		}
		g_clear_object(&loader->active_cancel);
		g_cond_broadcast(&loader->cond);
		g_mutex_unlock(&loader->lock);
		g_clear_object(&cancel);
		cvr_load_job_free(job);
		if (delivery)
			queue_load_delivery(loader, delivery);
		else
			cvr_load_result_free(result);
	}
	loader_unref(loader);
	return NULL;
}

static CvrLoader *loader_get(CvrState *st)
{
	CvrLoader *loader;

	if (st->loader)
		return st->loader;
	loader = g_new0(CvrLoader, 1);
	loader->refs = 1;
	g_mutex_init(&loader->lock);
	g_cond_init(&loader->cond);
	loader->context = g_main_context_ref_thread_default();
	loader->st = st;
	st->loader = loader;
	loader->thread = g_thread_new("cvr-load", load_worker,
				      loader_ref(loader));
	return loader;
}

void cvr_load_enqueue(CvrState *st, CvrLoadJob *job)
{
	CvrLoader *loader;
	guint64 generation = ++st->load_generation;

	job->generation = generation;
	loader = loader_get(st);
	g_mutex_lock(&loader->lock);
	loader->latest_generation = generation;
	if (loader->active_cancel)
		g_cancellable_cancel(loader->active_cancel);
	cvr_load_job_free(loader->pending);
	loader->pending = job;
	g_cond_signal(&loader->cond);
	g_mutex_unlock(&loader->lock);
}

void cvr_load_free(CvrState *st)
{
	CvrLoader *loader;

	if (!st || !st->loader)
		return;
	loader = st->loader;
	st->loader = NULL;
	g_mutex_lock(&loader->lock);
	loader->destroyed = TRUE;
	loader->stop = TRUE;
	loader->st = NULL;
	if (loader->active_cancel)
		g_cancellable_cancel(loader->active_cancel);
	cvr_load_job_free(loader->pending);
	loader->pending = NULL;
	g_cond_broadcast(&loader->cond);
	g_mutex_unlock(&loader->lock);
	g_thread_join(loader->thread);
	loader->thread = NULL;
	loader_unref(loader);
}
