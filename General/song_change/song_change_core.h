#ifndef SONG_CHANGE_CORE_H
#define SONG_CHANGE_CORE_H

#include <glib.h>

typedef struct SongChangeActions SongChangeActions;
typedef void (*SongChangeActionRecorder)(const gchar *command,
					 gpointer user_data);

SongChangeActions *song_change_actions_new(void);
void song_change_actions_free(SongChangeActions *actions);
void song_change_actions_set_commands(SongChangeActions *actions,
				      const gchar *start, const gchar *after,
				      const gchar *end);
void song_change_actions_set_recorder(SongChangeActions *actions,
				      SongChangeActionRecorder recorder,
				      gpointer user_data);
void song_change_actions_start(SongChangeActions *actions);
void song_change_actions_stop(SongChangeActions *actions);

#endif
