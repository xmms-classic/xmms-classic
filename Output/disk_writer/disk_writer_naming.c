/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2004  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2004  Haavard Kvaalen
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

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#include "disk_writer_naming.h"

static const gchar *path_basename(const gchar *path)
{
	const gchar *slash;

	slash = strrchr(path, '/');
	return slash != NULL ? slash + 1 : path;
}

static gboolean basename_is_empty(const gchar *path)
{
	return path == NULL || path_basename(path)[0] == '\0';
}

static void strip_last_extension(gchar *name)
{
	gchar *dot;

	dot = strrchr(name, '.');
	if (dot != NULL)
		*dot = '\0';
}

gboolean disk_writer_naming_needs_title(const gchar *filename,
					gboolean use_suffix)
{
	gchar *name;
	gboolean needs_title;

	if (filename == NULL)
		return TRUE;

	name = g_strdup(filename);
	if (!use_suffix)
		strip_last_extension(name);
	needs_title = basename_is_empty(name);
	g_free(name);

	return needs_title;
}

gchar *disk_writer_naming_build_path(const gchar *output_dir,
				     const gchar *filename,
				     const gchar *title,
				     gint pos,
				     gboolean use_suffix)
{
	gchar *name, *slash, *path;

	name = g_strdup(filename);
	if (!use_suffix && name != NULL)
		strip_last_extension(name);

	if (basename_is_empty(name))
	{
		g_free(name);
		name = g_strdup(title);
		while (name != NULL && (slash = strchr(name, '/')) != NULL)
			*slash = '-';

		if (basename_is_empty(name))
		{
			g_free(name);
			name = g_strdup_printf("xmms-%d", pos);
		}
	}

	path = g_strdup_printf("%s/%s.wav", output_dir, path_basename(name));
	g_free(name);

	return path;
}

gchar *disk_writer_naming_indexed_path(const gchar *path, guint index)
{
	gsize length = path ? strlen(path) : 0;
	const gchar *suffix = ".wav";
	gsize suffix_length = strlen(suffix);

	if (!path || index == 0)
		return g_strdup(path);
	if (length >= suffix_length &&
	    g_ascii_strcasecmp(path + length - suffix_length, suffix) == 0)
		return g_strdup_printf("%.*s-%u%s", (int) (length - suffix_length),
				       path, index, suffix);
	return g_strdup_printf("%s-%u", path, index);
}

FILE *disk_writer_naming_open_exclusive(const gchar *path,
					gchar **opened_path)
{
	guint index = 0;

	for (;;)
	{
		gchar *candidate = disk_writer_naming_indexed_path(path,
								   index);
		int fd = open(candidate, O_WRONLY | O_CREAT | O_EXCL, 0666);

		if (fd >= 0)
		{
			FILE *file = fdopen(fd, "wb");

			if (!file)
			{
				close(fd);
				unlink(candidate);
				g_free(candidate);
				return NULL;
			}
			if (opened_path)
				*opened_path = candidate;
			else
				g_free(candidate);
			return file;
		}
		int error = errno;

		g_free(candidate);
		if (error != EEXIST)
			return NULL;
		index++;
	}
}
