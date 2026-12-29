/*  CoverViewerXP plugin for XMMS Classic
 *  Copyright (C) 2026 XMMS Classic contributors
 *  Based on XMMS CoverViewerXP by Eric "Caligari" Villani (2003-2004)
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
#include "cvr_cache.h"
#include "cvr_covers.h"

typedef struct
{
	GdkPixbuf *pixbuf;
	gint edge;
}
ThumbSource;

static void thumb_unref(gpointer data)
{
	if (data)
		g_object_unref(data);
}

static void thumb_source_free(gpointer data)
{
	ThumbSource *source = data;

	if (!source)
		return;
	if (source->pixbuf)
		g_object_unref(source->pixbuf);
	g_free(source);
}

static gint thumb_key_compare(gconstpointer a, gconstpointer b)
{
	return g_strcmp0(a, b);
}

static void queue_remove_key(GQueue *queue, const gchar *key)
{
	GList *link = g_queue_find_custom(queue, key, thumb_key_compare);

	if (link)
	{
		g_free(link->data);
		g_queue_delete_link(queue, link);
	}
}

static void queue_touch_key(GQueue *queue, const gchar *key)
{
	GList *link = g_queue_find_custom(queue, key, thumb_key_compare);

	if (link)
	{
		g_queue_unlink(queue, link);
		g_queue_push_tail_link(queue, link);
	}
}

static void thumb_cache_init(CvrState *st)
{
	if (!st->thumb_cache)
		st->thumb_cache = g_hash_table_new_full(g_str_hash, g_str_equal,
						       g_free, thumb_unref);
	if (!st->thumb_cache_lru)
		st->thumb_cache_lru = g_queue_new();
	if (!st->thumb_source_cache)
		st->thumb_source_cache = g_hash_table_new_full(
			g_str_hash, g_str_equal, g_free, thumb_source_free);
	if (!st->thumb_source_cache_lru)
		st->thumb_source_cache_lru = g_queue_new();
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

static void source_cache_evict(CvrState *st)
{
	while (g_hash_table_size(st->thumb_source_cache) >=
	       CVR_THUMB_SOURCE_MAX)
	{
		gchar *old = g_queue_pop_head(st->thumb_source_cache_lru);

		if (!old)
			break;
		g_hash_table_remove(st->thumb_source_cache, old);
		g_free(old);
	}
}

static GdkPixbuf *source_pixbuf(CvrState *st, const gchar *path,
				gint need_edge)
{
	ThumbSource *source = g_hash_table_lookup(st->thumb_source_cache,
						  path);
	GdkPixbuf *pixbuf = NULL;

	if (source && source->edge >= need_edge)
	{
		queue_touch_key(st->thumb_source_cache_lru, path);
		return source->pixbuf;
	}
	if (source)
	{
		queue_remove_key(st->thumb_source_cache_lru, path);
		g_hash_table_remove(st->thumb_source_cache, path);
	}
	pixbuf = cvr_pixbuf_from_file_bounded(path, need_edge, NULL);
	if (!pixbuf)
		return NULL;
	source = g_new0(ThumbSource, 1);
	source->pixbuf = pixbuf;
	source->edge = need_edge;
	source_cache_evict(st);
	g_hash_table_insert(st->thumb_source_cache, g_strdup(path), source);
	g_queue_push_tail(st->thumb_source_cache_lru, g_strdup(path));
	return pixbuf;
}

GdkPixbuf *cvr_cache_thumb(CvrState *st, const gchar *path, gint width,
			   gint height)
{
	gchar *key;
	gpointer value = NULL;
	GdkPixbuf *pix, *small = NULL;
	gint edge;

	if (!st || !path || !*path || width <= 0 || height <= 0)
		return NULL;
	thumb_cache_init(st);
	key = g_strdup_printf("%dx%d:%s", width, height, path);
	if (g_hash_table_lookup_extended(st->thumb_cache, key, NULL, &value))
	{
		queue_touch_key(st->thumb_cache_lru, key);
		g_free(key);
		return value;
	}
	edge = MAX(CVR_THUMB_SOURCE_EDGE, MAX(width, height));
	pix = source_pixbuf(st, path, edge);
	if (pix)
		small = gdk_pixbuf_scale_simple(pix, width, height,
						GDK_INTERP_BILINEAR);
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
	g_clear_pointer(&st->thumb_source_cache, g_hash_table_unref);
	if (st->thumb_source_cache_lru)
	{
		g_queue_free_full(st->thumb_source_cache_lru, g_free);
		st->thumb_source_cache_lru = NULL;
	}
}
