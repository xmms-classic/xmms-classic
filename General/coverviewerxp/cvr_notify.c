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
#include "cvr_notify.h"
#include "cvr_dirty.h"
#include "cvr_lrc.h"

#include "xmms/main.h"
#include "xmms/playlist.h"
#include "xmms/playlist_notify.h"

static PlaylistRow *current_row(GPtrArray *rows)
{
	guint i;

	if (!rows || rows->len == 0)
		return NULL;
	for (i = 0; i < rows->len; i++)
	{
		PlaylistRow *row = g_ptr_array_index(rows, i);

		if (row->current)
			return row;
	}
	return g_ptr_array_index(rows, 0);
}

static void clear_track(CvrState *st)
{
	if (!st)
		return;
	st->playback_id = 0;
	if (st->current_file || st->info)
		cvr_window_update_track(st, NULL, NULL);
}

static void refresh_from_playlist(CvrState *st)
{
	GPtrArray *rows = playlist_snapshot_rows();
	PlaylistRow *row = current_row(rows);

	if (!row)
		clear_track(st);
	else if (g_strcmp0(row->filename, st->current_file) != 0)
	{
		st->playback_id = 0;
		cvr_window_update_track(st, row->filename, row->title);
	}
	playlist_rows_free(rows);
}

static void on_list(gpointer user_data)
{
	CvrState *st = user_data;

	if (!st || st->closing)
		return;
	refresh_from_playlist(st);
}

static void on_metadata(const PlaylistNotifyMetadata *metadata,
			gpointer user_data)
{
	CvrState *st = user_data;

	if (!st || st->closing)
		return;
	if (!metadata)
	{
		clear_track(st);
		return;
	}
	if (st->playback_id &&
	    metadata->playback_id == st->playback_id &&
	    g_strcmp0(metadata->filename, st->current_file) == 0)
		return;
	st->playback_id = metadata->playback_id;
	cvr_window_update_track(st, metadata->filename, metadata->title);
}

static void on_state(const PlaylistNotifyState *state, gpointer user_data)
{
	CvrState *st = user_data;
	gboolean redraw = FALSE;

	if (!st || st->closing || !state)
		return;
	if (state->shuffle != st->shuffle)
	{
		st->shuffle = state->shuffle;
		redraw = TRUE;
	}
	if (state->repeat != st->repeat)
	{
		st->repeat = state->repeat;
		redraw = TRUE;
	}
	if (redraw)
		cvr_window_redraw(st);
}

static void apply_position(CvrState *st, gint time_ms)
{
	gint old_active = st->active_line;
	gint old_scroll = st->lyrics_scroll;
	gint active;

	if (!st->lrc)
		return;
	active = cvr_lrc_active_line(st->lrc, time_ms);
	if (active == st->active_line)
		return;
	st->active_line = active;
	if (st->lyrics_visible && active >= 0 && active < st->lyrics_scroll)
		st->lyrics_scroll = active;
	cvr_queue_lyric_redraw(st, old_active, old_scroll);
}

static void on_position(const PlaylistNotifyPosition *position,
			gpointer user_data)
{
	CvrState *st = user_data;

	if (!st || st->closing || !position || !st->current_file)
		return;
	if (st->playback_id && position->playback_id &&
	    position->playback_id != st->playback_id)
		return;
	if (!st->playback_id)
		st->playback_id = position->playback_id;
	apply_position(st, position->time_ms);
}

void cvr_notify_connect(CvrState *st)
{
	if (!st)
		return;
	if (!st->metadata_listener_id)
		st->metadata_listener_id =
			playlist_notify_add_metadata_listener(on_metadata, st);
	if (!st->position_listener_id)
		st->position_listener_id =
			playlist_notify_add_position_listener(on_position, st);
	if (!st->list_listener_id)
		st->list_listener_id =
			playlist_notify_add_list_listener(on_list, st);
	if (!st->state_listener_id)
		st->state_listener_id =
			playlist_notify_add_state_listener(on_state, st);
	st->shuffle = cfg.shuffle;
	st->repeat = cfg.repeat;
	refresh_from_playlist(st);
}

void cvr_notify_disconnect(CvrState *st)
{
	if (!st)
		return;
	if (st->metadata_listener_id)
	{
		playlist_notify_remove_metadata_listener(
			st->metadata_listener_id);
		st->metadata_listener_id = 0;
	}
	if (st->position_listener_id)
	{
		playlist_notify_remove_position_listener(
			st->position_listener_id);
		st->position_listener_id = 0;
	}
	if (st->list_listener_id)
	{
		playlist_notify_remove_list_listener(st->list_listener_id);
		st->list_listener_id = 0;
	}
	if (st->state_listener_id)
	{
		playlist_notify_remove_state_listener(st->state_listener_id);
		st->state_listener_id = 0;
	}
}
