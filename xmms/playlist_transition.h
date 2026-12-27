#ifndef PLAYLIST_TRANSITION_H
#define PLAYLIST_TRANSITION_H

#include "playlist.h"

void playlist_transition_record_start(const PlaylistRow *row,
				      const PlaylistNotifyToken *token,
				      gint rate, gint freq, gint nch);

#endif
