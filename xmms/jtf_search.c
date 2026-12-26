/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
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

#include "jtf_search.h"

#include <ctype.h>
#include <string.h>

#define JTF_SEARCH_MAX_WORDS 20
#define JTF_SEARCH_SONG_SIZE 256

static guint parse_query(const gchar *query, gchar **words, gchar **storage)
{
	gchar *ptr;
	guint n_words = 0;

	*storage = g_strdup(query ? query : "");
	g_strdown(*storage);
	ptr = *storage;
	while (*ptr && n_words < JTF_SEARCH_MAX_WORDS)
	{
		while (*ptr == ' ')
			ptr++;
		if (!*ptr)
			break;
		words[n_words++] = ptr;
		while (*ptr && *ptr != ' ')
			ptr++;
		if (*ptr)
			*ptr++ = '\0';
	}

	return n_words;
}

static void build_song(const JtfSearchEntry *entry, gchar *song)
{
	const gchar *ptr;
	guint i = 0;

	if (entry->title)
		for (ptr = entry->title; *ptr && i < JTF_SEARCH_SONG_SIZE - 2;
		     i++, ptr++)
			song[i] = tolower(*ptr);
	if (entry->filename)
		for (ptr = entry->filename; *ptr && i < JTF_SEARCH_SONG_SIZE - 2;
		     i++, ptr++)
			song[i] = tolower(*ptr);
	song[i] = '\0';
}

static gboolean single_letter_matches(const JtfSearchEntry *entry,
				      gchar letter)
{
	gchar lower = tolower(letter);
	gchar upper = toupper(letter);

	if (entry->title &&
	    (strchr(entry->title, lower) || strchr(entry->title, upper)))
		return TRUE;
	if (entry->filename &&
	    (strchr(entry->filename, lower) || strchr(entry->filename, upper)))
		return TRUE;
	return FALSE;
}

static gboolean entry_matches(const JtfSearchEntry *entry, gchar **words,
			      guint n_words)
{
	gchar song[JTF_SEARCH_SONG_SIZE];
	guint i;

	build_song(entry, song);
	for (i = 0; i < n_words; i++)
		if (!strstr(song, words[i]))
			return FALSE;
	return TRUE;
}

GArray *jtf_search_positions_cancellable(const JtfSearchEntry *entries,
					 guint n_entries, const gchar *query,
					 GCancellable *cancellable,
					 GError **error)
{
	GArray *positions;
	gchar *words[JTF_SEARCH_MAX_WORDS];
	gchar *storage;
	gboolean single_letter;
	guint n_words, i;

	if (cancellable && g_cancellable_set_error_if_cancelled(cancellable, error))
		return NULL;
	words[0] = NULL;
	n_words = parse_query(query, words, &storage);
	single_letter = n_words == 1 && strlen(words[0]) == 1;
	positions = g_array_new(FALSE, FALSE, sizeof(guint));

	for (i = 0; i < n_entries; i++)
	{
		gboolean matched;

		if (cancellable && (i & 1023) == 0 &&
		    g_cancellable_set_error_if_cancelled(cancellable, error))
		{
			g_array_free(positions, TRUE);
			g_free(storage);
			return NULL;
		}
		if (n_words == 0)
			matched = TRUE;
		else if (single_letter)
			matched = single_letter_matches(&entries[i], words[0][0]);
		else
			matched = entry_matches(&entries[i], words, n_words);
		if (matched)
			g_array_append_val(positions, i);
	}

	g_free(storage);
	return positions;
}

GArray *jtf_search_positions(const JtfSearchEntry *entries,
			     guint n_entries, const gchar *query)
{
	return jtf_search_positions_cancellable(entries, n_entries, query,
						NULL, NULL);
}
