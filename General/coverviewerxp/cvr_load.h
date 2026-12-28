/*
 * CoverViewerXP plugin for XMMS Classic
 * Copyright (C) 2026 XMMS Classic contributors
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
#ifndef COVERVIEWERXP_CVR_LOAD_H
#define COVERVIEWERXP_CVR_LOAD_H

#include "cvr_cache.h"

typedef enum
{
	CVR_LOAD_TRACK,
	CVR_LOAD_COVERS,
	CVR_LOAD_COVER,
	CVR_LOAD_LYRICS
} CvrLoadKind;

typedef struct
{
	CvrLoadKind kind;
	guint64 generation;
	gchar *file;
	gchar *title;
	gchar *cover_dir;
	gchar *keywords;
	gchar *empty_picture;
	gchar *cover_path;
	GBytes *embedded_cover;
	CvrTrackInfo *info;
	guint cover_index;
	guint cover_count;
	gboolean has_embedded;
	gboolean reload_lyrics;
	gint max_edge;
} CvrLoadJob;

typedef struct
{
	CvrLoadKind kind;
	guint64 generation;
	CvrTrackInfo *info;
	CvrCoverList *covers;
	gchar *lyrics_path;
	CvrLrc *lrc;
	GdkPixbuf *cover_pixbuf;
	guint cover_index;
	guint cover_count;
	gboolean has_embedded;
	gboolean lyrics_loaded;
} CvrLoadResult;


typedef struct CvrLoader CvrLoader;

struct CvrLoader
{
	gint refs;
	GMutex lock;
	GCond cond;
	GMainContext *context;
	GThread *thread;
	CvrState *st;
	gboolean stop;
	gboolean destroyed;
	gboolean running;
	gint deliveries;
	CvrLoadJob *pending_track;
	CvrLoadJob *pending_aux;
	GCancellable *active_cancel;
	CvrLoadKind active_kind;
	guint64 latest_generation;
	guint64 latest_track_generation;
	guint deferred_kinds;
	gboolean deferred_reload_lyrics;
	gboolean track_busy;
};

CvrTrackInfo *cvr_load_info_copy(const CvrTrackInfo *src);
void cvr_load_job_free(CvrLoadJob *job);
void cvr_load_result_free(CvrLoadResult *result);
CvrLoadResult *cvr_load_run_job(CvrLoadJob *job, GCancellable *cancel);
void cvr_load_apply_result(CvrState *st, CvrLoadResult *result);
void cvr_load_enqueue(CvrState *st, CvrLoadJob *job);
void cvr_load_invalidate_track(CvrState *st);
void cvr_load_run_deferred(CvrState *st);


#endif
