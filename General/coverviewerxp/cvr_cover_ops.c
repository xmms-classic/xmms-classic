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
