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
#include "cvr_cache.h"
#include "cvr_controls.h"
#include "cvr_covers.h"
#include "cvr_frame.h"
#include "cvr_paths.h"
#include "cvr_title.h"
#include "cvr_load.h"

#include "xmms/skin.h"

static void thumb_unref(gpointer data)
{
	if (data)
		g_object_unref(data);
}

static gint thumb_key_compare(gconstpointer a, gconstpointer b)
{
	return g_strcmp0(a, b);
}

static void thumb_cache_init(CvrState *st)
{
	if (!st->thumb_cache)
		st->thumb_cache = g_hash_table_new_full(g_str_hash, g_str_equal,
						       g_free, thumb_unref);
	if (!st->thumb_cache_lru)
		st->thumb_cache_lru = g_queue_new();
}

static void thumb_cache_evict(CvrState *st)
{
	while (g_hash_table_size(st->thumb_cache) >= CVR_THUMB_CACHE_MAX)
	{
		gchar *old = g_queue_pop_head(st->thumb_cache_lru);

		if (!old)
			break;
		g_hash_table_remove(st->thumb_cache, old);
		g_free(old);
	}
}

static void thumb_cache_touch(CvrState *st, const gchar *key)
{
	GList *link = g_queue_find_custom(st->thumb_cache_lru, key,
					  thumb_key_compare);

	if (link)
	{
		g_queue_unlink(st->thumb_cache_lru, link);
		g_queue_push_tail_link(st->thumb_cache_lru, link);
	}
}

GdkPixbuf *cvr_cache_thumb(CvrState *st, const gchar *path, gint width, gint height)
{
	gchar *key;
	gpointer value = NULL;
	GdkPixbuf *pix, *small = NULL;

	if (!st || !path || !*path || width <= 0 || height <= 0)
		return NULL;
	thumb_cache_init(st);
	key = g_strdup_printf("%dx%d:%s", width, height, path);
	if (g_hash_table_lookup_extended(st->thumb_cache, key, NULL, &value))
	{
		thumb_cache_touch(st, key);
		g_free(key);
		return value;
	}
	pix = cvr_pixbuf_from_file_bounded(path, MAX(width, height), NULL);
	if (pix)
	{
		small = gdk_pixbuf_scale_simple(pix, width, height, GDK_INTERP_BILINEAR);
		g_object_unref(pix);
	}
	thumb_cache_evict(st);
	g_hash_table_insert(st->thumb_cache, key, small);
	g_queue_push_tail(st->thumb_cache_lru, g_strdup(key));
	return small;
}

void cvr_thumb_cache_invalidate(CvrState *st)
{
	if (!st)
		return;
	g_clear_pointer(&st->thumb_cache, g_hash_table_unref);
	if (st->thumb_cache_lru)
	{
		g_queue_free_full(st->thumb_cache_lru, g_free);
		st->thumb_cache_lru = NULL;
	}
}

static GdkPixbuf *load_scaled_icon(const gchar *name, gint size)
{
	gchar *path = cvr_asset_path(name);
	GdkPixbuf *icon = cvr_pixbuf_from_file(path);
	GdkPixbuf *small = NULL;

	g_free(path);
	if (icon)
	{
		small = gdk_pixbuf_scale_simple(icon, size, size, GDK_INTERP_BILINEAR);
		g_object_unref(icon);
	}
	return small;
}

void cvr_lyrics_icon_cache_clear(CvrState *st)
{
	if (!st)
		return;
	g_clear_object(&st->lyrics_icon_yes);
	g_clear_object(&st->lyrics_icon_no);
	st->lyrics_icon_px = 0;
}

GdkPixbuf *cvr_cache_lyrics_icon(CvrState *st, gboolean lyrics_visible, gdouble phys_scale)
{
	gint isz = MAX(1, (gint) (16 * phys_scale + 0.5));

	if (!st)
		return NULL;
	if (st->lyrics_icon_px != isz)
	{
		cvr_lyrics_icon_cache_clear(st);
		st->lyrics_icon_yes = load_scaled_icon("lyrics_yes.png", isz);
		st->lyrics_icon_no = load_scaled_icon("lyrics_no.png", isz);
		st->lyrics_icon_px = isz;
	}
	return lyrics_visible ? st->lyrics_icon_yes : st->lyrics_icon_no;
}

void cvr_chrome_cache_clear(CvrState *st)
{
	if (!st)
		return;
	g_clear_pointer(&st->chrome_cache, cairo_surface_destroy);
	st->chrome_cache_w = 0;
	st->chrome_cache_h = 0;
	st->chrome_cache_skin = NULL;
	st->chrome_cache_skin_id = 0;
}

void cvr_cache_chrome_paint(CvrState *st, cairo_t *cr, gint width, gint height,
			    const CvrLayout *l, const GdkRGBA *bg)
{
	gint skin_id = skin ? skin_get_id() : 0;
	gint skin_scale = cvr_window_skin_scale(st);
	gboolean hit;

	if (!st || !cr || width <= 0 || height <= 0)
		return;
	hit = st->chrome_cache && st->chrome_cache_w == width &&
		st->chrome_cache_h == height &&
		st->chrome_cache_skin == skin &&
		st->chrome_cache_skin_id == skin_id &&
		st->chrome_cache_skin_scale == skin_scale &&
		st->chrome_cache_title_h == l->title_h &&
		st->chrome_cache_index_h == l->index_h &&
		st->chrome_cache_controls == l->controls &&
		st->chrome_cache_show_title == st->cfg.show_title &&
		st->chrome_cache_show_index == st->cfg.show_index &&
		st->chrome_cache_show_buttons == st->cfg.show_buttons &&
		st->chrome_cache_shuffle == st->shuffle &&
		st->chrome_cache_repeat == st->repeat;
	if (!hit)
	{
		cairo_t *ccr;

		if (!st->chrome_cache || st->chrome_cache_w != width ||
		    st->chrome_cache_h != height)
		{
			g_clear_pointer(&st->chrome_cache, cairo_surface_destroy);
			st->chrome_cache = cairo_image_surface_create(
				CAIRO_FORMAT_ARGB32, width, height);
			st->chrome_cache_w = width;
			st->chrome_cache_h = height;
		}
		ccr = cairo_create(st->chrome_cache);
		gdk_cairo_set_source_rgba(ccr, bg);
		cairo_paint(ccr);
		cvr_frame_paint_cached(st, ccr, width, height);
		cvr_controls_paint(st, ccr, width, height, l);
		cairo_destroy(ccr);
		st->chrome_cache_skin = skin;
		st->chrome_cache_skin_id = skin_id;
		st->chrome_cache_skin_scale = skin_scale;
		st->chrome_cache_title_h = l->title_h;
		st->chrome_cache_index_h = l->index_h;
		st->chrome_cache_controls = l->controls;
		st->chrome_cache_show_title = st->cfg.show_title;
		st->chrome_cache_show_index = st->cfg.show_index;
		st->chrome_cache_show_buttons = st->cfg.show_buttons;
		st->chrome_cache_shuffle = st->shuffle;
		st->chrome_cache_repeat = st->repeat;
	}

	cairo_save(cr);
	cairo_set_source_surface(cr, st->chrome_cache, 0, 0);
	cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
	cairo_paint(cr);
	cairo_restore(cr);
}

static GdkPixbuf *bound_pixbuf(GdkPixbuf *pixbuf, gint max_edge)
{
	gint width, height, tw, th;
	gdouble scale;
	GdkPixbuf *small;

	if (!pixbuf || max_edge <= 0)
		return pixbuf;
	width = gdk_pixbuf_get_width(pixbuf);
	height = gdk_pixbuf_get_height(pixbuf);
	if (width <= max_edge && height <= max_edge)
		return pixbuf;
	scale = MIN((gdouble) max_edge / width, (gdouble) max_edge / height);
	tw = MAX(1, (gint) (width * scale + 0.5));
	th = MAX(1, (gint) (height * scale + 0.5));
	small = gdk_pixbuf_scale_simple(pixbuf, tw, th, GDK_INTERP_BILINEAR);
	if (!small)
		return pixbuf;
	g_object_unref(pixbuf);
	return small;
}

static GdkPixbuf *prepare_cover(const gchar *path, GBytes *embedded,
				const gchar *empty_picture, gint max_edge,
				GCancellable *cancel)
{
	GdkPixbuf *pixbuf = NULL;

	if (path && *path)
		pixbuf = cvr_pixbuf_from_file_bounded(path, max_edge, cancel);
	if (!pixbuf && embedded)
		pixbuf = cvr_pixbuf_from_bytes_bounded(embedded, max_edge,
						       cancel);
	if (!pixbuf && empty_picture && *empty_picture)
		pixbuf = cvr_pixbuf_from_file_bounded(empty_picture, max_edge,
						      cancel);
	return bound_pixbuf(pixbuf, max_edge);
}

static void prepare_lyrics(const CvrTrackInfo *info, gchar **path,
			   CvrLrc **lrc)
{
	*path = NULL;
	*lrc = NULL;
	if (!info)
		return;
	*path = cvr_lyrics_file_path(info->artist, info->title);
	if (g_file_test(*path, G_FILE_TEST_IS_REGULAR))
		*lrc = cvr_lrc_parse_file(*path);
}

static guint cover_index_clamp(const CvrCoverList *covers, guint index)
{
	guint count = covers && covers->paths ? covers->paths->len : 0;

	if (count == 0)
		return 0;
	return index < count ? index : 0;
}

static const gchar *cover_path_at(const CvrCoverList *covers, guint index)
{
	if (!covers || !covers->paths || index >= covers->paths->len)
		return NULL;
	return g_ptr_array_index(covers->paths, index);
}

CvrLoadResult *cvr_load_run_job(CvrLoadJob *job, GCancellable *cancel)
{
	CvrLoadResult *result;

	if (g_cancellable_is_cancelled(cancel))
		return NULL;
	result = g_new0(CvrLoadResult, 1);
	result->kind = job->kind;
	result->generation = job->generation;
	switch (job->kind)
	{
	case CVR_LOAD_TRACK:
	{
		CvrTrackInfo *info = NULL;

		if (job->file && *job->file)
			info = cvr_track_info_from_file(job->file);
		else if (job->title && *job->title)
			info = cvr_track_info_from_title(job->title);
		result->info = info;
		result->covers = cvr_covers_find(info, job->file,
						 job->cover_dir,
						 job->keywords);
		result->cover_index = 0;
		result->cover_count = result->covers->paths->len;
		result->has_embedded = info && info->cover;
		prepare_lyrics(info, &result->lyrics_path, &result->lrc);
		result->lyrics_loaded = TRUE;
		if (!g_cancellable_is_cancelled(cancel))
			result->cover_pixbuf = prepare_cover(
				cover_path_at(result->covers, 0),
				info ? info->cover : NULL,
				job->empty_picture, job->max_edge, cancel);
		break;
	}
	case CVR_LOAD_COVERS:
		result->covers = cvr_covers_find(job->info, job->file,
						 job->cover_dir,
						 job->keywords);
		result->cover_index = cover_index_clamp(result->covers,
							job->cover_index);
		result->cover_count = result->covers->paths->len;
		result->has_embedded = job->info && job->info->cover;
		if (job->reload_lyrics)
		{
			prepare_lyrics(job->info, &result->lyrics_path,
				       &result->lrc);
			result->lyrics_loaded = TRUE;
		}
		if (!g_cancellable_is_cancelled(cancel))
			result->cover_pixbuf = prepare_cover(
				cover_path_at(result->covers,
					      result->cover_index),
				job->info ? job->info->cover : NULL,
				job->empty_picture, job->max_edge, cancel);
		break;
	case CVR_LOAD_COVER:
		result->cover_index = job->cover_index;
		result->cover_count = job->cover_count;
		result->has_embedded = job->has_embedded;
		if (!g_cancellable_is_cancelled(cancel))
			result->cover_pixbuf = prepare_cover(
				job->cover_path, job->embedded_cover,
				job->empty_picture, job->max_edge, cancel);
		break;
	case CVR_LOAD_LYRICS:
		prepare_lyrics(job->info, &result->lyrics_path, &result->lrc);
		result->lyrics_loaded = TRUE;
		break;
	}
	return result;
}

static void apply_lyrics(CvrState *st, gchar *path, CvrLrc *lrc)
{
	cvr_lrc_free(st->lrc);
	st->lrc = lrc;
	g_free(st->lyrics_path);
	st->lyrics_path = path;
	st->active_line = -1;
	st->lyrics_scroll = 0;
}

void cvr_load_apply_result(CvrState *st, CvrLoadResult *result)
{
	st->loaded_generation = result->generation;
	switch (result->kind)
	{
	case CVR_LOAD_TRACK:
		cvr_track_info_free(st->info);
		st->info = result->info;
		result->info = NULL;
		cvr_cover_list_free(st->covers);
		st->covers = result->covers;
		result->covers = NULL;
		st->cover_index = result->cover_index;
		st->slide_elapsed_ms = 0;
		cvr_thumb_cache_invalidate(st);
		cvr_title_reset(st);
		apply_lyrics(st, result->lyrics_path, result->lrc);
		result->lyrics_path = NULL;
		result->lrc = NULL;
		cvr_window_apply_cover_pixbuf(st, result->cover_pixbuf,
					      result->cover_count,
					      result->has_embedded);
		result->cover_pixbuf = NULL;
		if (st->covers_changed)
			st->covers_changed(st->covers_changed_data);
		cvr_load_run_deferred(st);
		break;
	case CVR_LOAD_COVERS:
		cvr_cover_list_free(st->covers);
		st->covers = result->covers;
		result->covers = NULL;
		st->cover_index = result->cover_index;
		st->slide_elapsed_ms = 0;
		cvr_thumb_cache_invalidate(st);
		if (result->lyrics_loaded)
		{
			apply_lyrics(st, result->lyrics_path, result->lrc);
			result->lyrics_path = NULL;
			result->lrc = NULL;
		}
		cvr_window_apply_cover_pixbuf(st, result->cover_pixbuf,
					      result->cover_count,
					      result->has_embedded);
		result->cover_pixbuf = NULL;
		if (st->covers_changed)
			st->covers_changed(st->covers_changed_data);
		break;
	case CVR_LOAD_COVER:
		cvr_window_apply_cover_pixbuf(st, result->cover_pixbuf,
					      result->cover_count,
					      result->has_embedded);
		result->cover_pixbuf = NULL;
		break;
	case CVR_LOAD_LYRICS:
		apply_lyrics(st, result->lyrics_path, result->lrc);
		result->lyrics_path = NULL;
		result->lrc = NULL;
		cvr_window_redraw(st);
		break;
	}
}


void cvr_load_wait(CvrState *st)
{
	CvrLoader *loader = st ? st->loader : NULL;

	if (!loader)
		return;
	for (;;)
	{
		gboolean idle, wait_delivery;
		GMainContext *context = g_main_context_ref(loader->context);

		g_mutex_lock(&loader->lock);
		idle = !loader->running && !loader->pending_track &&
		       !loader->pending_aux && loader->deliveries == 0 &&
		       loader->deferred_kinds == 0;
		g_mutex_unlock(&loader->lock);
		if (idle)
		{
			g_main_context_unref(context);
			break;
		}
		while (g_main_context_pending(context))
			g_main_context_iteration(context, FALSE);
		g_mutex_lock(&loader->lock);
		idle = !loader->running && !loader->pending_track &&
		       !loader->pending_aux && loader->deliveries == 0 &&
		       loader->deferred_kinds == 0;
		wait_delivery = loader->deliveries > 0;
		g_mutex_unlock(&loader->lock);
		if (!idle)
		{
			if (wait_delivery)
				g_main_context_iteration(context, TRUE);
			else
				g_usleep(1000);
		}
		g_main_context_unref(context);
		if (idle)
			break;
	}
}
