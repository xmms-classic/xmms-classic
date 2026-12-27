/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026  XMMS Classic contributors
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

#include "playlist_transition.h"
#include "playback_notify.h"

void playlist_transition_record_start(const PlaylistRow *row,
				      const PlaylistNotifyToken *token,
				      gint rate, gint freq, gint nch)
{
	PlaylistNotifyMetadata metadata = {
		.playback_id = token ? token->playback_id : 0,
		.playlist_pos = row ? row->position : -1,
		.filename = row ? row->filename : "",
		.title = row ? row->title : "",
		.length = row ? row->length : -1,
		.rate = rate,
		.freq = freq,
		.nch = nch,
	};

	playback_notify_record_transition(PLAYLIST_NOTIFY_TRANSITION_STARTED,
					  &metadata, TRUE);
}

static void record_stop_or_end(PlaylistNotifyTransitionKind kind)
{
	PlaylistRow *row = playlist_snapshot_current();
	PlaylistNotifyMetadata metadata = {
		.playback_id = playlist_notify_playback_id(),
		.playlist_pos = row ? row->position : -1,
		.filename = row ? row->filename : "",
		.title = row ? row->title : "",
		.length = row ? row->length : -1,
		.rate = 0,
		.freq = 0,
		.nch = 0,
	};

	playback_notify_record_transition(kind, &metadata, FALSE);
	playlist_row_free(row);
}

void playlist_notify_playback_stopped(void)
{
	record_stop_or_end(PLAYLIST_NOTIFY_TRANSITION_STOPPED);
}

void playlist_notify_playback_ended(void)
{
	record_stop_or_end(PLAYLIST_NOTIFY_TRANSITION_ENDED);
}
