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

#include "xmms/skin.h"

static void thumb_unref(gpointer data)
{
	if (data)
		g_object_unref(data);
}

GdkPixbuf *cvr_cache_thumb(CvrState *st, const gchar *path, gint width, gint height)
{
	gchar *key;
	gpointer value = NULL;
	GdkPixbuf *pix, *small = NULL;

	if (!st || !path || !*path || width <= 0 || height <= 0)
		return NULL;
	if (!st->thumb_cache)
		st->thumb_cache = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, thumb_unref);
	key = g_strdup_printf("%dx%d:%s", width, height, path);
	if (g_hash_table_lookup_extended(st->thumb_cache, key, NULL, &value))
	{
		g_free(key);
		return value;
	}
	pix = cvr_pixbuf_from_file(path);
	if (pix)
	{
		small = gdk_pixbuf_scale_simple(pix, width, height, GDK_INTERP_BILINEAR);
		g_object_unref(pix);
	}
	if (g_hash_table_size(st->thumb_cache) >= CVR_THUMB_CACHE_MAX)
		g_hash_table_remove_all(st->thumb_cache);
	g_hash_table_insert(st->thumb_cache, key, small);
	return small;
}

void cvr_thumb_cache_invalidate(CvrState *st)
{
	if (st)
		g_clear_pointer(&st->thumb_cache, g_hash_table_unref);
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
