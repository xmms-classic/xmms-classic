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

#ifndef XMMS_JTF_SEARCH_H
#define XMMS_JTF_SEARCH_H

#include <glib.h>
#include <gio/gio.h>

typedef struct
{
	const gchar *title;
	const gchar *filename;
} JtfSearchEntry;

/* Return indices of entries that match every whitespace-separated query word. */
GArray *jtf_search_positions(const JtfSearchEntry *entries,
			     guint n_entries, const gchar *query);
GArray *jtf_search_positions_cancellable(const JtfSearchEntry *entries,
					 guint n_entries, const gchar *query,
					 GCancellable *cancellable,
					 GError **error);

#endif
