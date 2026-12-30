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
#include <sys/stat.h>
#include <unistd.h>

struct devino {
	dev_t dev;
	ino_t ino;
};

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

static gboolean dir_cancelled(const gint *cancelled, GCancellable *cancellable)
{
	return (cancelled && g_atomic_int_get(cancelled)) ||
		(cancellable && g_cancellable_is_cancelled(cancellable));
}

static GList *playlist_dir_find_files(char *path, GHashTable *htab,
				      const gint *cancelled,
				      GCancellable *cancellable);

GList *playlist_dir_collect_files(char *path, const gint *cancelled,
				  GCancellable *cancellable)
{
	GHashTable *htab;
	GList *list;

	htab = g_hash_table_new(devino_hash, devino_compare);
	list = playlist_dir_find_files(path, htab, cancelled, cancellable);
	g_hash_table_foreach_remove(htab, devino_destroy, NULL);
	g_hash_table_destroy(htab);
	return list;
}

static GList *playlist_dir_find_files(char *path, GHashTable *htab,
				      const gint *cancelled,
				      GCancellable *cancellable)
{
	DIR *dir;
	struct dirent *dirent;
	struct stat statbuf;
	char *temp;
	GList *list = NULL, *ilist;
	struct devino *devino;

	if (dir_cancelled(cancelled, cancellable))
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
		if (dir_cancelled(cancelled, cancellable))
		{
			g_list_free_full(list, g_free);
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

		if (dir_cancelled(cancelled, cancellable))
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

			sub = playlist_dir_find_files(filename, htab, cancelled,
						      cancellable);
			g_free(filename);
			list = g_list_concat(list, sub);
			if (dir_cancelled(cancelled, cancellable))
				break;
		}
		else if (input_check_file(filename))
			list = g_list_prepend(list, filename);
		else
			g_free(filename);
	}
	closedir(dir);
	g_free(temp);
	if (dir_cancelled(cancelled, cancellable))
	{
		g_list_free_full(list, g_free);
		return NULL;
	}
	return list;
}
