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
