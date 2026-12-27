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
#include "playback_notify.h"
#include <time.h>
#include "libxmms/util.h"
#include "libxmms/charset.h"
#include <sys/stat.h>
#include <unistd.h>

static GList *playlist_shuffle_list(GList *list);

typedef struct
{
	time_t mtime;
	gboolean valid;
} SortMtime;

static GHashTable *sort_mtime_table;

static void sort_mtime_free(gpointer data)
{
	g_free(data);
}

static int playlist_sort_by_title_cmpfunc(PlaylistEntry * a, PlaylistEntry * b)
{
	char *a_title, *b_title;

	if (a->title)
		a_title = a->title;
	else
	{
		if (strrchr(a->filename, '/'))
			a_title = strrchr(a->filename, '/') + 1;
		else
			a_title = a->filename;
	}

	if (b->title)
		b_title = b->title;
	else
	{
		if (strrchr(a->filename, '/'))
			b_title = strrchr(b->filename, '/') + 1;
		else
			b_title = b->filename;

	}
	return strcasecmp(a_title, b_title);
}

void playlist_sort_by_title(void)
{
	PL_LOCK();
	playlist = g_list_sort(playlist, (GCompareFunc) playlist_sort_by_title_cmpfunc);
	PL_UNLOCK();
	playlist_persist_mark_dirty();
}

static int playlist_sort_by_filename_cmpfunc(PlaylistEntry * a, PlaylistEntry * b)
{
	char *a_filename, *b_filename;

	if (strrchr(a->filename, '/'))
		a_filename = strrchr(a->filename, '/') + 1;
	else
		a_filename = a->filename;

	if (strrchr(b->filename,'/'))
		b_filename = strrchr(b->filename, '/') + 1;
	else
		b_filename = b->filename;

	return strcasecmp(a_filename, b_filename);
}

void playlist_sort_by_filename(void)
{
	PL_LOCK();
	playlist = g_list_sort(playlist, (GCompareFunc) playlist_sort_by_filename_cmpfunc);
	PL_UNLOCK();
	playlist_persist_mark_dirty();
}

int playlist_sort_str_by_path_cmpfunc(gconstpointer pa, gconstpointer pb)
{
	const char *a = pa, *b = pb;
	char *posa, *posb;

	posa = strrchr(a, '/');
	posb = strrchr(b, '/');

	if (posa && posb && (posa - a != posb - b))
	{
		int len, ret = 0;
		if (posa - a > posb - b && a[posb - b] == '/')
		{
			len = posb - b;
			ret = -1;
		}
		else if (posb - b > posa - a && b[posa - a] == '/')
		{
			len = posa - a;
			ret = 1;
		}
		if (ret && !strncasecmp(a, b, len))
			return ret;
	}
	return strcasecmp(a, b);
}

static int playlist_sort_by_path_cmpfunc(PlaylistEntry * a, PlaylistEntry * b)
{
	return playlist_sort_str_by_path_cmpfunc(a->filename, b->filename);
}

void playlist_sort_by_path(void)
{
	PL_LOCK();
	playlist = g_list_sort(playlist, (GCompareFunc) playlist_sort_by_path_cmpfunc);
	PL_UNLOCK();
	playlist_persist_mark_dirty();
}

static int playlist_sort_by_date_cmpfunc(PlaylistEntry * a, PlaylistEntry * b)
{
	SortMtime *ma = g_hash_table_lookup(sort_mtime_table, a->filename);
	SortMtime *mb = g_hash_table_lookup(sort_mtime_table, b->filename);

	if (ma && ma->valid && mb && mb->valid)
	{
		if (ma->mtime == mb->mtime)
			return 0;
		return (mb->mtime - ma->mtime) > 0 ? -1 : 1;
	}
	if (ma && ma->valid)
		return -1;
	if (mb && mb->valid)
		return 1;
	return playlist_sort_by_filename_cmpfunc(a, b);
}

static GHashTable *playlist_date_times(void)
{
	GList *names = NULL, *node;
	GHashTable *times = g_hash_table_new_full(g_str_hash, g_str_equal,
						  g_free, sort_mtime_free);

	PL_LOCK();
	for (node = playlist; node; node = g_list_next(node))
	{
		PlaylistEntry *entry = node->data;
		if (entry && entry->filename)
			names = g_list_prepend(names, g_strdup(entry->filename));
	}
	PL_UNLOCK();

	for (node = names; node; node = g_list_next(node))
	{
		const char *filename = node->data;
		SortMtime *mtime;
		struct stat buf;

		if (g_hash_table_contains(times, filename))
			continue;
		mtime = g_new0(SortMtime, 1);
		if (!lstat(filename, &buf))
		{
			mtime->mtime = buf.st_mtime;
			mtime->valid = TRUE;
		}
		g_hash_table_insert(times, g_strdup(filename), mtime);
	}
	g_list_free_full(names, g_free);
	return times;
}

void playlist_sort_by_date(void)
{
	GHashTable *times = playlist_date_times();

	PL_LOCK();
	sort_mtime_table = times;
	playlist = g_list_sort(playlist, (GCompareFunc) playlist_sort_by_date_cmpfunc);
	sort_mtime_table = NULL;
	PL_UNLOCK();
	playlist_persist_mark_dirty();
	g_hash_table_destroy(times);
}

static GList* playlist_sort_selected(GList *list, GCompareFunc cmpfunc)
{
	GList *list1, *list2;
	GList *temp_list = NULL;
	GList *index_list = NULL;


	list1 = g_list_last(list);

	while (list1)
	{
		list2 = g_list_previous(list1);
		if (((PlaylistEntry *) list1->data)->selected)
		{
			gpointer idx;
			idx = GINT_TO_POINTER(g_list_position(list, list1));
			index_list = g_list_prepend(index_list, idx);
			list = g_list_remove_link(list, list1);
			temp_list = g_list_concat(list1, temp_list);
		}
		list1 = list2;
	}

	if (cmpfunc)
		temp_list = g_list_sort(temp_list, cmpfunc);
	else
		temp_list = playlist_shuffle_list(temp_list);

	list1 = temp_list;
	list2 = index_list;

	while (list2)
	{
		if (!list1)
		{
			g_log(NULL, G_LOG_LEVEL_CRITICAL,
			      "%s: Error during list sorting. "
			      "Possibly dropped some playlist-entries.",
			      PACKAGE);
			break;
		}
		list = g_list_insert(list, list1->data, GPOINTER_TO_INT(list2->data));
		list2 = g_list_next(list2);
		list1 = g_list_next(list1);
	}
	g_list_free(index_list);
	g_list_free(temp_list);

	return list;
}

void playlist_sort_selected_by_title(void)
{
	PL_LOCK();
	playlist = playlist_sort_selected(playlist, (GCompareFunc) playlist_sort_by_title_cmpfunc);
	PL_UNLOCK();
	playlist_persist_mark_dirty();
}

void playlist_sort_selected_by_filename(void)
{
	PL_LOCK();
	playlist = playlist_sort_selected(playlist, (GCompareFunc) playlist_sort_by_filename_cmpfunc);
	PL_UNLOCK();
	playlist_persist_mark_dirty();
}

void playlist_sort_selected_by_path(void)
{
	PL_LOCK();
	playlist = playlist_sort_selected(playlist, (GCompareFunc) playlist_sort_by_path_cmpfunc);
	PL_UNLOCK();
	playlist_persist_mark_dirty();
}

void playlist_sort_selected_by_date(void)
{
	GHashTable *times = playlist_date_times();

	PL_LOCK();
	sort_mtime_table = times;
	playlist = playlist_sort_selected(playlist, (GCompareFunc) playlist_sort_by_date_cmpfunc);
	sort_mtime_table = NULL;
	PL_UNLOCK();
	playlist_persist_mark_dirty();
	g_hash_table_destroy(times);
}

void playlist_reverse(void)
{
	PL_LOCK();
	playlist = g_list_reverse(playlist);
	PL_UNLOCK();
	playlist_persist_mark_dirty();
}

static GList *playlist_shuffle_list(GList *list)
{
	int len = g_list_length(list);
	int i, j;
	GList *node, **ptrs;

	if (!len)
		return NULL;

	ptrs = g_new(GList *, len);

	for (node = list, i = 0; i < len; node = g_list_next(node), i++)
		ptrs[i] = node;

	j = (int)(random() / (RAND_MAX + 1.0) * len);
	list = ptrs[j];
	ptrs[j]->next = NULL;
	ptrs[j] = ptrs[0];

	for (i = 1; i < len; i++)
	{
		j = (int)(random() / (RAND_MAX + 1.0) * (len - i));
		list->prev = ptrs[i + j];
		ptrs[i + j]->next = list;
		list = ptrs[i + j];
		ptrs[i + j] = ptrs[i];
	}
	list->prev = NULL;

	g_free(ptrs);

	return list;
}

void playlist_random(void)
{
	PL_LOCK();

	playlist = playlist_shuffle_list(playlist);

	PL_UNLOCK();
	playlist_persist_mark_dirty();
}

void playlist_randomize_selected(void)
{
	PL_LOCK();
	playlist = playlist_sort_selected(playlist, NULL);
	PL_UNLOCK();
	playlist_persist_mark_dirty();
}

GList * playlist_get_selected(void)
{
	GList *node, *list = NULL;
	int i = 0;

	PL_LOCK();
	for (node = get_playlist(); node != 0; node = g_list_next(node), i++)
	{
		PlaylistEntry *entry = node->data;
		if (entry->selected)
			list = g_list_prepend(list, GINT_TO_POINTER(i));
	}
	PL_UNLOCK();
	return g_list_reverse(list);
}

int playlist_get_num_selected(void)
{
	GList *node;
	int num = 0;

	PL_LOCK();
	for (node = get_playlist(); node != 0; node = g_list_next(node))
	{
		PlaylistEntry *entry = node->data;
		if (entry->selected)
			num++;
	}
	PL_UNLOCK();
	return num;
}

void playlist_generate_shuffle_list(void)
{
	PL_LOCK();
	__playlist_generate_shuffle_list();
	PL_UNLOCK();
}

void __playlist_generate_shuffle_list(void)
{

	GList *node;

	if (shuffle_list)
	{
		g_list_free(shuffle_list);
		shuffle_list = NULL;
	}

	if (!cfg.shuffle || !playlist)
		return;

	shuffle_list = playlist_shuffle_list(g_list_copy(playlist));

	if (playlist_current_locked())
	{
		int i = g_list_index(shuffle_list, playlist_current_locked());
		node = g_list_nth(shuffle_list, i);
		shuffle_list = g_list_remove_link(shuffle_list, node);
		shuffle_list = g_list_prepend(shuffle_list, node->data);
	}
}

void playlist_select_all(gboolean set)
{
	GList *list;

	PL_LOCK();
	list = get_playlist();
	while (list)
	{
		PlaylistEntry *entry = list->data;
		entry->selected = set;
		list = list->next;
	}
	PL_UNLOCK();
}

void playlist_select_invert_all(void)
{
	GList *list;

	PL_LOCK();
	list = get_playlist();
	while (list)
	{
		PlaylistEntry *entry = list->data;
		entry->selected = !entry->selected;
		list = list->next;
	}
	PL_UNLOCK();
}

gboolean playlist_select_invert(int num)
{
	GList *list;
	gboolean retv = FALSE;

	PL_LOCK();
	if ((list = g_list_nth(get_playlist(), num)) != NULL)
	{
		PlaylistEntry *entry = list->data;
		entry->selected = !entry->selected;
		retv = TRUE;
	}
	PL_UNLOCK();

	return retv;
}

void playlist_select_range(int min, int max, gboolean sel)
{
	GList *list;
	int i;

	if (min > max)
	{
		int tmp = min;
		min = max;
		max = tmp;
	}

	PL_LOCK();
	list = g_list_nth(get_playlist(), min);
	for (i = min; i <= max && list; i++)
	{
		PlaylistEntry *entry = list->data;
		entry->selected = sel;
		list = list->next;
	}
	PL_UNLOCK();
}

void playlist_set_shuffle(gboolean shuffle)
{
	PL_LOCK();
	cfg.shuffle = shuffle;
	__playlist_generate_shuffle_list();
	PL_UNLOCK();
	playback_notify_state(cfg.shuffle, cfg.repeat,
			      !cfg.no_playlist_advance);
}
