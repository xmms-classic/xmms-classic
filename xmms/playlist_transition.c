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
