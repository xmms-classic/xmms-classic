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

gboolean playlist_get_info_going = FALSE;
static gboolean playlist_get_info_scan_active = FALSE;
static pthread_t playlist_get_info_thread;

typedef struct { PlaylistEntry *entry; char *filename; gboolean dead; } DeadFileEntry;

void playlist_request_info_scan(void)
{
	playlist_get_info_scan_active = TRUE;
}

void playlist_fileinfo(int pos)
{
	char *path = NULL;
	GList *node;

	PL_LOCK();
	if ((node = g_list_nth(get_playlist(), pos)) != NULL)
	{
		PlaylistEntry *entry = node->data;
		path = g_strdup(entry->filename);
	}
	PL_UNLOCK();
	if (path)
	{
		input_file_info_box(path);
		g_free(path);
	}
}

void playlist_fileinfo_current(void)
{
	char *path = NULL;
	PL_LOCK();

	if (get_playlist() && playlist_current_locked())
		path = g_strdup(playlist_current_locked()->filename);
	PL_UNLOCK();
	if (path)
	{
		input_file_info_box(path);
		g_free(path);
	}
}

gboolean playlist_get_info_entry(PlaylistEntry *entry)
{
	char *temp_filename, *temp_title;
	int temp_length;

	temp_filename = g_strdup(entry->filename);
	temp_title = NULL;
	temp_length = -1;

	PL_UNLOCK();
	input_get_song_info(temp_filename, &temp_title, &temp_length);
	PL_LOCK();
	g_free(temp_filename);

	if (!temp_title && temp_length == -1)
		return FALSE;

	if (g_list_index(get_playlist(), entry) == -1)
		return FALSE;

	entry->title = temp_title;
	entry->length = temp_length;
	if (playlist_persist_metadata_enabled())
		playlist_persist_mark_dirty();

	return TRUE;
}

static void *playlist_get_info_func(void *arg)
{
	GList *node;
	gboolean update_playlistwin = FALSE, update_mainwin = FALSE;
	PlaylistEntry *entry;

	while (playlist_get_info_going)
	{
		if (cfg.get_info_on_load && playlist_get_info_scan_active)
		{
			PL_LOCK();
			for (node = get_playlist(); node; node = g_list_next(node))
			{
				entry = node->data;
				if (entry->title || entry->length != -1)
					continue;
				if (!playlist_get_info_entry(entry))
				{
					if (g_list_index(get_playlist(), entry) == -1)
						node = get_playlist();
				}
				else if (entry->title || entry->length != -1)
				{
					update_playlistwin = TRUE;
					if (entry == playlist_current_locked())
						update_mainwin = TRUE;
					break;
				}
			}
			PL_UNLOCK();

			if (!node)
				playlist_get_info_scan_active = FALSE;
		}
		else if (!cfg.get_info_on_load && cfg.get_info_on_demand &&
			 cfg.playlist_visible && !cfg.playlist_shaded)
		{
			gboolean found = FALSE;
			gint first, count;

			playlist_notify_get_viewport(&first, &count);
			if (first < 0)
				first = 0;

			PL_LOCK();
			if (!get_playlist())
			{
				PL_UNLOCK();
				xmms_usleep(1000000);
				continue;
			}

			for (node = g_list_nth(get_playlist(), first);
			     node && g_list_position(get_playlist(), node) <
				     first + count;
			     node = g_list_next(node))
			{
				entry = node->data;
				if (entry->title || entry->length != -1)
					continue;

				if (!playlist_get_info_entry(entry))
				{
					if (g_list_index(get_playlist(), entry) == -1)
						node = g_list_nth(get_playlist(), first);
				}
				else if (entry->title || entry->length != -1)
				{
					update_playlistwin = TRUE;
					if (entry == playlist_current_locked())
						update_mainwin = TRUE;
					found = TRUE;
					break;
				}
			}
			PL_UNLOCK();
			if (!found)
			{
				xmms_usleep(500000);
				continue;
			}
		}
		else
			xmms_usleep(500000);

		if (update_playlistwin)
		{
			playlist_notify_list();
			update_playlistwin = FALSE;
		}
		if (update_mainwin)
		{
			playlist_notify_info_text();
			update_mainwin = FALSE;
		}
	}
	pthread_exit(NULL);
}

void playlist_start_get_info_thread(void)
{
	playlist_get_info_going = TRUE;
	pthread_create(&playlist_get_info_thread, NULL,
		       playlist_get_info_func, NULL);
}

void playlist_stop_get_info_thread(void)
{
	playlist_get_info_going = FALSE;
	pthread_join(playlist_get_info_thread, NULL);
}

void playlist_start_get_info_scan(void)
{
	playlist_request_info_scan();
}

static void dead_file_entry_free(gpointer data)
{
	DeadFileEntry *entry = data;
	g_free(entry->filename);
	g_free(entry);
}

static void probe_dead_file(DeadFileEntry *candidate)
{
	GList *scan = input_scan_dir(candidate->filename);

	if (scan)
		g_list_free(scan);
	else if (access(candidate->filename, R_OK))
		candidate->dead = TRUE;
}

void playlist_remove_dead_files(void)
{
	GList *node, *item, *candidates = NULL;
	gboolean list_changed = FALSE;
	PL_LOCK();
	for (node = playlist; node; node = g_list_next(node))
	{
		PlaylistEntry *entry = node->data;
		DeadFileEntry *candidate;

		if (!entry || !entry->filename ||
		    strstr(entry->filename, "://"))
			continue;
		candidate = g_new0(DeadFileEntry, 1);
		candidate->entry = entry;
		candidate->filename = g_strdup(entry->filename);
		candidates = g_list_append(candidates, candidate);
	}
	PL_UNLOCK();

	for (item = candidates; item; item = g_list_next(item))
		probe_dead_file(item->data);

	PL_LOCK();
	for (item = candidates; item; item = g_list_next(item))
	{
		DeadFileEntry *candidate = item->data;
		gboolean set_info_text = FALSE, restart_playing = FALSE;

		if (!candidate->dead ||
		    (candidate->entry == playlist_current_locked() &&
		     get_input_playing()) ||
		    !(node = g_list_find(playlist, candidate->entry)))
			continue;
		playlist_delete_node(node, &set_info_text, &restart_playing);
		if (set_info_text)
			list_changed = TRUE;
	}
	PL_UNLOCK();

	g_list_free_full(candidates, dead_file_entry_free);
	if (list_changed)
	{
		playlist_generate_shuffle_list();
		playlist_notify_list();
	}
}

void playlist_get_total_time(gulong *total_time, gulong *selection_time, gboolean *total_more, gboolean *selection_more)
{
	GList *list;
	PlaylistEntry *entry;

	*total_time = 0;
	*selection_time = 0;
	*total_more = FALSE;
	*selection_more = FALSE;

	PL_LOCK();
	list = get_playlist();
	while (list)
	{
		entry = list->data;
		if (entry->length != -1)
			*total_time += entry->length / 1000;
		else
			*total_more = TRUE;
		if (entry->selected)
		{
			if (entry->length != -1)
				*selection_time += entry->length / 1000;
			else
				*selection_more = TRUE;
		}
		list = g_list_next(list);
	}
	PL_UNLOCK();
}

gboolean playlist_read_info_selection(void)
{
	GList *node;
	gboolean retval = FALSE;

	PL_LOCK();
	for (node = get_playlist(); node; node = node->next)
	{
		PlaylistEntry *entry = node->data;
		if (entry->selected)
		{
			retval = TRUE;
			if (entry->title)
				g_free(entry->title);
			entry->title = NULL;
			entry->length = -1;
			if (!playlist_get_info_entry(entry))
			{
				if (g_list_index(get_playlist(), entry) == -1)
					node = get_playlist();
			}
		}
	}
	PL_UNLOCK();
	if (retval && playlist_persist_metadata_enabled())
		playlist_persist_mark_dirty();
	playlist_notify_list();
	return retval;
}

void playlist_read_info(int pos)
{
	GList *node;
	gboolean changed = FALSE;

	PL_LOCK();
	if ((node = g_list_nth(get_playlist(), pos)) != NULL)
	{
		PlaylistEntry *entry = node->data;

		if (entry->title)
			g_free(entry->title);
		entry->title = NULL;
		entry->length = -1;
		playlist_get_info_entry(entry);
		changed = TRUE;
	}
	PL_UNLOCK();
	if (changed && playlist_persist_metadata_enabled())
		playlist_persist_mark_dirty();
	playlist_notify_list();
}
