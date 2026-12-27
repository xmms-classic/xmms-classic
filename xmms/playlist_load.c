/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2006  Haavard Kvaalen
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
#include <time.h>
#include "libxmms/util.h"
#include "libxmms/charset.h"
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
	g_free(key);
	return TRUE;
}

static GList* playlist_dir_find_files(char *path, gboolean background, GHashTable *htab)
{
	DIR *dir;
	struct dirent *dirent;
	struct stat statbuf;
	char *temp;
	GList *list = NULL, *ilist;
	struct devino *devino;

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
		node = ilist;
		while (node)
		{
			char *name = g_strconcat(temp, node->data, NULL);
			list = g_list_prepend(list, name);
			g_free(node->data);
			node = g_list_next(node);
		}
		g_list_free(ilist);
		g_free(temp);
		return list;
	}

	if ((dir = opendir(path)) == NULL)
	{
		g_free(temp);
		return 0;
	}

	while ((dirent = readdir(dir)) != NULL)
	{
		char *filename;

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
			sub = playlist_dir_find_files(filename,
						      background, htab);
			g_free(filename);
			list = g_list_concat(list, sub);
		}
		else if (input_check_file(filename))
			list = g_list_prepend(list, filename);
		else
			g_free(filename);

		while (background && g_main_context_pending(NULL))
			g_main_context_iteration(NULL, FALSE);
	}
	closedir(dir);
	g_free(temp);

	return list;
}

guint playlist_ins_dir(char *path, long pos, gboolean background)
{
	guint entries = 0;
	GList *list, *node;
	GHashTable *htab;

	htab = g_hash_table_new(devino_hash, devino_compare);

	list = playlist_dir_find_files(path, background, htab);
	list = g_list_sort(list, playlist_sort_str_by_path_cmpfunc);

	g_hash_table_foreach_remove(htab, devino_destroy, NULL);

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

gboolean playlist_save(char *filename, gboolean is_pls)
{
	return playlist_persist_write(filename, is_pls);
}

gboolean playlist_load(char * filename)
{
	return playlist_load_ins(filename, -1);
}

static void playlist_load_ins_file(char *filename, char *playlist_name,
				   long pos, char *title, int len)
{
	char *temp, *path;

	if (cfg.use_backslash_as_dir_delimiter)
	{
		while ((temp = strchr(filename, '\\')) != NULL)
		      *temp = '/';
	}

	if (filename[0] != '/' && !strstr(filename, "://"))
	{
		path = g_strdup(playlist_name);
		temp = strrchr(path, '/');
		if (temp)
			*temp = '\0';
		else
		{
			__playlist_ins_with_info(filename, pos, title, len);
			return;
		}
		temp = g_strdup_printf("%s/%s", path, filename);
		__playlist_ins_with_info(temp, pos, title, len);
		g_free(temp);
		g_free(path);
	}
	else
		__playlist_ins_with_info(filename, pos, title, len);
}

static void parse_extm3u_info(char *info, char **title, int *length)
{
	char *str;

	*title = NULL;
	*length = -1;

	if (!info)
		return;

	g_return_if_fail(strlen(info) >= 8);

	*length = atoi(info + 8);
	if (*length <= 0)
		*length = -1;
	else
		*length *= 1000;
	if ((str = strchr(info, ',')) != NULL)
	{
		char *repaired;

		*title = g_strdup(str + 1);
		g_strstrip(*title);
		repaired = xmms_charset_repair_double_utf8(*title);
		if (repaired)
		{
			g_free(*title);
			*title = repaired;
		}
		if (strlen(*title) < 1)
		{
			g_free(*title);
			*title = NULL;
		}
	}
}

guint playlist_load_ins(char * filename, long pos)
{
	FILE *file;
	char *line, *ext;
	guint entries = 0;
	int linelen = 1024;
	gboolean extm3u = FALSE;
	char *ext_info = NULL, *ext_title = NULL;
	int ext_len = -1;

	ext = strrchr(filename, '.');
	if (ext && !strcasecmp(ext, ".pls"))
	{
		int noe, i;

		line = read_ini_string(filename, "playlist", "NumberOfEntries");
		if (line == NULL)
			return 0;

		noe = atoi(line);
		g_free(line);

		for (i = 1; i <= noe; i++)
		{
			char key[15];
			g_snprintf(key, 15, "File%d", i);
			line = read_ini_string_no_comment(filename,
							  "playlist", key);
			g_snprintf(key, 15, "Title%d", i);
			if (cfg.use_pl_metadata)
				ext_title = read_ini_string_no_comment(
						filename, "playlist", key);
			else
				ext_title = NULL;
			if (line != NULL)
			{
				playlist_load_ins_file(line, filename, pos,
						       ext_title, -1);
				entries++;
				if (pos >= 0)
					pos++;
				g_free(line);
			}
			g_free(ext_title);
		}
		playlist_generate_shuffle_list();
		playlist_notify_list();
		return entries;
	}


	if ((file = fopen(filename, "r")) == NULL)
		return 0;

	line = g_malloc(linelen);
	while (fgets(line, linelen, file))
	{
		while (strlen(line) == linelen - 1 &&
		       line[strlen(line) - 1] != '\n')
		{
			linelen += 1024;
			line = g_realloc(line, linelen);
			fgets(&line[strlen(line)], 1024, file);
		}
		while (line[strlen(line) - 1] == '\r' ||
		       line[strlen(line) - 1] == '\n')
			line[strlen(line) - 1] = '\0';

		if (!strncmp(line, "#EXTM3U", 8))
		{
			extm3u = TRUE;
			continue;
		}

		if (extm3u && !strncmp(line, "#EXTINF:", 8))
		{
			if (ext_info)
				g_free(ext_info);
			ext_info = g_strdup(line);
			continue;
		}

		if (line[0] == '#')
		{
			if (ext_info)
			{
				g_free(ext_info);
				ext_info = NULL;
			}
			continue;
		}

		if (extm3u)
		{
			if (cfg.use_pl_metadata)
				parse_extm3u_info(ext_info, &ext_title, &ext_len);
			g_free(ext_info);
			ext_info = NULL;
		}

		playlist_load_ins_file(line, filename, pos, ext_title, ext_len);

		g_free(ext_title);
		ext_title = NULL;
		ext_len = -1;

		entries++;
		if (pos >= 0)
			pos++;
	}
	fclose(file);
	g_free(line);
	playlist_generate_shuffle_list();
	playlist_notify_list();

	return entries;
}
