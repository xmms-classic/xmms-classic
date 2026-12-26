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

#ifndef XMMS_JTF_PREPARE_H
#define XMMS_JTF_PREPARE_H

#include <glib.h>
#include <gio/gio.h>
#include "jtf_search.h"
#include "playlist.h"

typedef struct _JtfPreparedResult JtfPreparedResult;
typedef struct _JtfPrepare JtfPrepare;

typedef GPtrArray *(*JtfPrepareSnapshotFunc)(gpointer user_data,
					     GCancellable *cancellable);
typedef void (*JtfPrepareCallback)(JtfPreparedResult *result,
				   gpointer user_data);

struct _JtfPreparedResult
{
	guint64 generation;
	GPtrArray *rows;
	GArray *positions;
	gboolean sorted;
};

JtfPrepare *jtf_prepare_new(JtfPrepareSnapshotFunc snapshot,
			    gpointer snapshot_data,
			    GDestroyNotify snapshot_data_destroy,
			    JtfPrepareCallback callback,
			    gpointer callback_data,
			    GDestroyNotify callback_data_destroy);
void jtf_prepare_submit(JtfPrepare *prepare, guint64 generation,
			const gchar *query, gboolean sort);
void jtf_prepare_free(JtfPrepare *prepare);
guint jtf_prepared_result_length(const JtfPreparedResult *result);
const PlaylistRow *jtf_prepared_result_row_at(const JtfPreparedResult *result,
					      guint index);
void jtf_prepared_result_free(JtfPreparedResult *result);

#endif
