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

#include <string.h>
#include <gio/gio.h>

static gboolean has_suffix_nocase(const gchar *name, const gchar *suffix)
{
	gsize name_len, suffix_len;

	if (!name || !suffix)
		return FALSE;
	name_len = strlen(name);
	suffix_len = strlen(suffix);
	return name_len >= suffix_len &&
	       g_ascii_strcasecmp(name + name_len - suffix_len, suffix) == 0;
}

gboolean cvr_image_supported(const gchar *path)
{
	return has_suffix_nocase(path, ".jpg") ||
	       has_suffix_nocase(path, ".jpeg") ||
	       has_suffix_nocase(path, ".png") ||
	       has_suffix_nocase(path, ".gif") ||
	       has_suffix_nocase(path, ".bmp");
}

static gboolean contains_nocase(const gchar *haystack, const gchar *needle)
{
	gchar *h, *n;
	gboolean found;

	if (!needle || !*needle)
		return TRUE;
	h = g_utf8_casefold(haystack ? haystack : "", -1);
	n = g_utf8_casefold(needle, -1);
	found = strstr(h, n) != NULL;
	g_free(h);
	g_free(n);
	return found;
}

static gboolean matches_track(const gchar *filename, const CvrTrackInfo *info)
{
	gchar *base;
	gboolean result = TRUE;
	gboolean has_any = FALSE;

	if (!info)
		return FALSE;
	base = g_path_get_basename(filename);
	if (info->artist && *info->artist)
		has_any = TRUE;
	if (info->album && *info->album)
		has_any = TRUE;
	if (info->title && *info->title)
		has_any = TRUE;
	if (!has_any)
	{
		g_free(base);
		return TRUE;
	}
	if (info->artist && info->album)
		result = contains_nocase(base, info->artist) &&
			 contains_nocase(base, info->album);
	else if (info->artist && info->title)
		result = contains_nocase(base, info->artist) &&
			 contains_nocase(base, info->title);
	else if (info->title)
		result = contains_nocase(base, info->title);
	else
		result = contains_nocase(base, info->artist);
	g_free(base);
	return result;
}

static gint keyword_rank(const gchar *path, gchar **keywords)
{
	gchar *base = g_path_get_basename(path);
	gint rank = G_MAXINT;
	guint i;

	for (i = 0; keywords && keywords[i]; i++)
	{
		if (*keywords[i] && contains_nocase(base, keywords[i]))
		{
			rank = (gint) i;
			break;
		}
	}
	g_free(base);
	return rank;
}

static gint cover_compare(const gchar *a, const gchar *b, gchar **keywords)
{
	gint rank_a = keyword_rank(a, keywords);
	gint rank_b = keyword_rank(b, keywords);
	gchar *base_a, *base_b;
	gint result;

	if (rank_a != rank_b)
		return rank_a < rank_b ? -1 : 1;
	base_a = g_utf8_casefold(a, -1);
	base_b = g_utf8_casefold(b, -1);
	result = strcmp(base_a, base_b);
	g_free(base_a);
	g_free(base_b);
	return result;
}

static void insert_sorted(GPtrArray *paths, gchar *path, gchar **keywords)
{
	guint i = paths->len;

	g_ptr_array_add(paths, path);
	while (i > 0)
	{
		gchar *prev = g_ptr_array_index(paths, i - 1);

		if (cover_compare(prev, path, keywords) <= 0)
			break;
		paths->pdata[i] = prev;
		i--;
	}
	paths->pdata[i] = path;
}

static void scan_directory(GPtrArray *paths, const gchar *dir,
			   const CvrTrackInfo *info, gboolean filter,
			   gchar **keywords)
{
	GDir *handle;
	const gchar *name;
	GHashTable *seen = g_hash_table_new(g_str_hash, g_str_equal);
	guint i;

	if (!dir || !*dir)
	{
		g_hash_table_destroy(seen);
		return;
	}
	for (i = 0; i < paths->len; i++)
		g_hash_table_add(seen, g_ptr_array_index(paths, i));
	handle = g_dir_open(dir, 0, NULL);
	if (!handle)
	{
		g_hash_table_destroy(seen);
		return;
	}
	while ((name = g_dir_read_name(handle)) != NULL)
	{
		gchar *path;

		if (!cvr_image_supported(name))
			continue;
		path = g_build_filename(dir, name, NULL);
		if (g_file_test(path, G_FILE_TEST_IS_REGULAR) &&
		    (!filter || matches_track(path, info)) &&
		    !g_hash_table_contains(seen, path))
		{
			insert_sorted(paths, path, keywords);
			g_hash_table_add(seen, path);
		}
		else
			g_free(path);
	}
	g_dir_close(handle);
	g_hash_table_destroy(seen);
}

CvrCoverList *cvr_covers_find(const CvrTrackInfo *info,
			      const gchar *track_filename,
			      const gchar *cover_dir,
			      const gchar *keywords)
{
	CvrCoverList *list = g_new0(CvrCoverList, 1);
	gchar **words = NULL;
	gchar *track_dir = NULL;
	gboolean same_dir;

	list->paths = g_ptr_array_new_with_free_func(g_free);
	if (keywords && *keywords)
		words = g_strsplit_set(keywords, " ,\t", -1);
	if (track_filename && !strstr(track_filename, "://"))
	{
		track_dir = g_path_get_dirname(track_filename);
		if (!g_file_test(track_dir, G_FILE_TEST_IS_DIR))
			g_clear_pointer(&track_dir, g_free);
	}
	if (track_dir)
	{
		list->album_dir = g_strdup(track_dir);
		scan_directory(list->paths, track_dir, info, FALSE, words);
	}
	same_dir = track_dir && cover_dir &&
		   g_strcmp0(track_dir, cover_dir) == 0;
	if (cover_dir && *cover_dir && !same_dir)
		scan_directory(list->paths, cover_dir, info, TRUE, words);
	g_free(track_dir);
	g_strfreev(words);
	return list;
}

void cvr_cover_list_free(CvrCoverList *list)
{
	if (!list)
		return;
	g_ptr_array_free(list->paths, TRUE);
	g_free(list->album_dir);
	g_free(list);
}

GdkPixbuf *cvr_pixbuf_from_file(const gchar *path)
{
	GdkPixbuf *pixbuf;
	GError *error = NULL;
	gint width, height;

	if (!path || !*path)
		return NULL;
	pixbuf = gdk_pixbuf_new_from_file(path, &error);
	if (!pixbuf)
	{
		if (error)
			g_error_free(error);
		return NULL;
	}
	width = gdk_pixbuf_get_width(pixbuf);
	height = gdk_pixbuf_get_height(pixbuf);
	if (width <= 0 || height <= 0)
	{
		g_object_unref(pixbuf);
		return NULL;
	}
	return pixbuf;
}

GdkPixbuf *cvr_pixbuf_from_bytes(GBytes *bytes)
{
	GdkPixbufLoader *loader;
	GdkPixbuf *pixbuf = NULL;
	const guint8 *data;
	gsize size;
	gboolean ok;

	if (!bytes)
		return NULL;
	data = g_bytes_get_data(bytes, &size);
	if (!data || size == 0)
		return NULL;
	loader = gdk_pixbuf_loader_new();
	ok = gdk_pixbuf_loader_write(loader, data, size, NULL);
	if (ok)
		ok = gdk_pixbuf_loader_close(loader, NULL);
	else
		gdk_pixbuf_loader_close(loader, NULL);
	if (ok)
		pixbuf = gdk_pixbuf_loader_get_pixbuf(loader);
	if (pixbuf)
		g_object_ref(pixbuf);
	g_object_unref(loader);
	return pixbuf;
}

#define CVR_DECODE_MAX_PIXELS (32 * 1024 * 1024)
#define CVR_DECODE_CHUNK 4096

typedef struct
{
	gint max_edge;
	gboolean rejected;
} BoundedDecode;

static void bounded_size_prepared(GdkPixbufLoader *loader, gint width,
				  gint height, gpointer data)
{
	BoundedDecode *state = data;
	gint target_w, target_h;
	gdouble scale;

	if (width <= 0 || height <= 0 ||
	    (gint64) width * height > CVR_DECODE_MAX_PIXELS)
	{
		state->rejected = TRUE;
		gdk_pixbuf_loader_set_size(loader, 1, 1);
		return;
	}
	if (state->max_edge <= 0 ||
	    (width <= state->max_edge && height <= state->max_edge))
		return;
	scale = MIN((gdouble) state->max_edge / width,
		    (gdouble) state->max_edge / height);
	target_w = MAX(1, (gint) (width * scale + 0.5));
	target_h = MAX(1, (gint) (height * scale + 0.5));
	gdk_pixbuf_loader_set_size(loader, target_w, target_h);
}

static GdkPixbuf *load_bounded_stream(GInputStream *stream, gint max_edge,
				      GCancellable *cancel)
{
	GdkPixbufLoader *loader;
	BoundedDecode state = { max_edge, FALSE };
	GdkPixbuf *pixbuf = NULL, *loaded;
	guchar buf[CVR_DECODE_CHUNK];
	gssize n;
	gboolean ok = TRUE;

	loader = gdk_pixbuf_loader_new();
	g_signal_connect(loader, "size-prepared",
			 G_CALLBACK(bounded_size_prepared), &state);
	while (!state.rejected)
	{
		if (g_cancellable_is_cancelled(cancel))
		{
			ok = FALSE;
			break;
		}
		n = g_input_stream_read(stream, buf, sizeof buf, cancel, NULL);
		if (n <= 0)
		{
			if (n < 0)
				ok = FALSE;
			break;
		}
		if (!gdk_pixbuf_loader_write(loader, buf, (gsize) n, NULL))
		{
			ok = FALSE;
			break;
		}
	}
	if (!gdk_pixbuf_loader_close(loader, NULL))
		ok = FALSE;
	if (ok && !state.rejected)
	{
		loaded = gdk_pixbuf_loader_get_pixbuf(loader);
		if (loaded && gdk_pixbuf_get_width(loaded) > 0 &&
		    gdk_pixbuf_get_height(loaded) > 0)
			pixbuf = g_object_ref(loaded);
	}
	g_object_unref(loader);
	return pixbuf;
}

GdkPixbuf *cvr_pixbuf_from_file_bounded(const gchar *path, gint max_edge,
					GCancellable *cancel)
{
	GFile *file;
	GFileInputStream *stream;
	GdkPixbuf *pixbuf;

	if (!path || !*path)
		return NULL;
	file = g_file_new_for_path(path);
	stream = g_file_read(file, cancel, NULL);
	g_object_unref(file);
	if (!stream)
		return NULL;
	pixbuf = load_bounded_stream(G_INPUT_STREAM(stream), max_edge, cancel);
	g_object_unref(stream);
	return pixbuf;
}

GdkPixbuf *cvr_pixbuf_from_bytes_bounded(GBytes *bytes, gint max_edge,
					 GCancellable *cancel)
{
	GInputStream *stream;
	GdkPixbuf *pixbuf;

	if (!bytes || g_bytes_get_size(bytes) == 0)
		return NULL;
	stream = g_memory_input_stream_new_from_bytes(bytes);
	pixbuf = load_bounded_stream(stream, max_edge, cancel);
	g_object_unref(stream);
	return pixbuf;
}
