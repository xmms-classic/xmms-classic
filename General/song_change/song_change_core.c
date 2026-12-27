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
#include "song_change_core.h"
#include "xmms/playlist_notify.h"
#include "libxmms/formatter.h"

#include <signal.h>
#include <string.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct
{
	gint pos;
	gchar *filename;
	gchar *title;
	gint length;
	gint rate;
	gint freq;
	gint nch;
}
SongChangeTrack;

struct SongChangeActions
{
	gchar *cmd_line;
	gchar *cmd_line_after;
	gchar *cmd_line_end;
	SongChangeActionRecorder recorder;
	gpointer recorder_data;
	guint transition_listener;
	guint metadata_listener;
	guint position_listener;
	gboolean active_track;
	gboolean playing;
	gboolean after_done;
	guint64 playback_id;
	guint64 ended_id;
	gboolean ended_valid;
	SongChangeTrack track;
};

static void bury_child(int sig)
{
	(void) sig;
	waitpid(-1, NULL, WNOHANG);
}

static void execute_command(const gchar *cmd)
{
	char *argv[4] = { "/bin/sh", "-c", NULL, NULL };
	int i;

	argv[2] = (char *) cmd;
	signal(SIGCHLD, bury_child);
	if (fork() == 0)
	{
		for (i = 3; i < 255; i++)
			close(i);
		execv("/bin/sh", argv);
		_exit(127);
	}
}

static gchar *escape_shell_chars(const gchar *string)
{
	const gchar *special = "$`\"\\";
	const gchar *in = string ? string : "";
	gchar *out;
	gchar *escaped;
	int num = 0;

	while (*in != '\0')
		if (strchr(special, *in++))
			num++;
	escaped = g_malloc(strlen(string ? string : "") + num + 1);
	in = string ? string : "";
	out = escaped;
	while (*in != '\0')
	{
		if (strchr(special, *in))
			*out++ = '\\';
		*out++ = *in++;
	}
	*out = '\0';
	return escaped;
}

static void track_clear(SongChangeTrack *track)
{
	g_free(track->filename);
	g_free(track->title);
	memset(track, 0, sizeof *track);
}

static void track_set_values(SongChangeTrack *track, gint pos,
			     const gchar *filename, const gchar *title,
			     gint length, gint rate, gint freq, gint nch)
{
	g_free(track->filename);
	g_free(track->title);
	track->pos = pos;
	track->filename = g_strdup(filename ? filename : "");
	track->title = g_strdup(title ? title : "");
	track->length = length;
	track->rate = rate;
	track->freq = freq;
	track->nch = nch;
}

static void run_command(SongChangeActions *actions, const gchar *cmd,
			const SongChangeTrack *track, gboolean playing)
{
	Formatter *formatter;
	gchar *temp, *shstring;
	gchar numbuf[16];

	if (!cmd || !*cmd)
		return;
	formatter = xmms_formatter_new();
	temp = escape_shell_chars(track->title);
	xmms_formatter_associate(formatter, 's', temp);
	xmms_formatter_associate(formatter, 'n', temp);
	g_free(temp);
	temp = escape_shell_chars(track->filename);
	xmms_formatter_associate(formatter, 'f', temp);
	g_free(temp);
	g_snprintf(numbuf, sizeof numbuf, "%02d", track->pos + 1);
	xmms_formatter_associate(formatter, 't', numbuf);
	if (track->length != -1)
		g_snprintf(numbuf, sizeof numbuf, "%d", track->length);
	else
		g_strlcpy(numbuf, "0", sizeof numbuf);
	xmms_formatter_associate(formatter, 'l', numbuf);
	g_snprintf(numbuf, sizeof numbuf, "%d", track->rate);
	xmms_formatter_associate(formatter, 'r', numbuf);
	g_snprintf(numbuf, sizeof numbuf, "%d", track->freq);
	xmms_formatter_associate(formatter, 'F', numbuf);
	g_snprintf(numbuf, sizeof numbuf, "%d", track->nch);
	xmms_formatter_associate(formatter, 'c', numbuf);
	xmms_formatter_associate(formatter, 'p', playing ? "1" : "0");
	shstring = xmms_formatter_format(formatter, (char *) cmd);
	xmms_formatter_destroy(formatter);
	if (shstring)
	{
		if (actions->recorder)
			actions->recorder(shstring, actions->recorder_data);
		else
			execute_command(shstring);
		g_free(shstring);
	}
}

static void update_track(SongChangeActions *actions,
			 const PlaylistNotifyTransition *transition)
{
	track_set_values(&actions->track, transition->playlist_pos,
			 transition->filename, transition->title,
			 transition->length, transition->rate,
			 transition->freq, transition->nch);
}

static void on_transition(const PlaylistNotifyTransition *transition,
			  gpointer user_data)
{
	SongChangeActions *actions = user_data;

	if (!transition)
		return;
	switch (transition->kind)
	{
	case PLAYLIST_NOTIFY_TRANSITION_STARTED:
		if (actions->active_track &&
		    actions->playback_id == transition->playback_id)
		{
			update_track(actions, transition);
			return;
		}
		actions->active_track = TRUE;
		actions->playing = transition->playing;
		actions->after_done = FALSE;
		actions->playback_id = transition->playback_id;
		update_track(actions, transition);
		run_command(actions, actions->cmd_line, &actions->track,
			    transition->playing);
		break;
	case PLAYLIST_NOTIFY_TRANSITION_STOPPED:
		if (!actions->active_track ||
		    actions->playback_id == transition->playback_id)
		{
			actions->active_track = FALSE;
			actions->playing = transition->playing;
		}
		break;
	case PLAYLIST_NOTIFY_TRANSITION_ENDED:
		actions->active_track = FALSE;
		actions->playing = transition->playing;
		if (actions->ended_valid &&
		    actions->ended_id == transition->playback_id)
			break;
		actions->ended_valid = TRUE;
		actions->ended_id = transition->playback_id;
		update_track(actions, transition);
		run_command(actions, actions->cmd_line_end, &actions->track,
			    transition->playing);
		break;
	}
}

static void on_metadata(const PlaylistNotifyMetadata *metadata,
			gpointer user_data)
{
	SongChangeActions *actions = user_data;

	if (!metadata || !actions->active_track ||
	    metadata->playback_id != actions->playback_id)
		return;
	track_set_values(&actions->track, metadata->playlist_pos,
			 metadata->filename, metadata->title,
			 metadata->length, metadata->rate,
			 metadata->freq, metadata->nch);
}

static void on_position(const PlaylistNotifyPosition *position,
			gpointer user_data)
{
	SongChangeActions *actions = user_data;

	if (!position || !actions->active_track || !actions->playing ||
	    position->playback_id != actions->playback_id ||
	    actions->after_done)
		return;
	if (actions->track.length - position->time_ms < 100)
	{
		actions->after_done = TRUE;
		run_command(actions, actions->cmd_line_after, &actions->track,
			    TRUE);
	}
}

SongChangeActions *song_change_actions_new(void)
{
	SongChangeActions *actions = g_new0(SongChangeActions, 1);

	actions->cmd_line = g_strdup("");
	actions->cmd_line_after = g_strdup("");
	actions->cmd_line_end = g_strdup("");
	return actions;
}

void song_change_actions_set_commands(SongChangeActions *actions,
				      const gchar *start, const gchar *after,
				      const gchar *end)
{
	if (!actions)
		return;
	g_free(actions->cmd_line);
	g_free(actions->cmd_line_after);
	g_free(actions->cmd_line_end);
	actions->cmd_line = g_strdup(start ? start : "");
	actions->cmd_line_after = g_strdup(after ? after : "");
	actions->cmd_line_end = g_strdup(end ? end : "");
}

void song_change_actions_set_recorder(SongChangeActions *actions,
				      SongChangeActionRecorder recorder,
				      gpointer user_data)
{
	if (!actions)
		return;
	actions->recorder = recorder;
	actions->recorder_data = user_data;
}

void song_change_actions_start(SongChangeActions *actions)
{
	if (!actions || actions->transition_listener)
		return;
	actions->active_track = FALSE;
	actions->playing = FALSE;
	actions->after_done = FALSE;
	actions->playback_id = 0;
	actions->ended_valid = FALSE;
	track_clear(&actions->track);
	actions->transition_listener =
		playlist_notify_add_transition_listener(on_transition,
							actions);
	actions->metadata_listener =
		playlist_notify_add_metadata_listener(on_metadata, actions);
	actions->position_listener =
		playlist_notify_add_position_listener(on_position, actions);
}

void song_change_actions_stop(SongChangeActions *actions)
{
	if (!actions)
		return;
	if (actions->transition_listener)
		playlist_notify_remove_transition_listener(
			actions->transition_listener);
	if (actions->metadata_listener)
		playlist_notify_remove_metadata_listener(
			actions->metadata_listener);
	if (actions->position_listener)
		playlist_notify_remove_position_listener(
			actions->position_listener);
	actions->transition_listener = 0;
	actions->metadata_listener = 0;
	actions->position_listener = 0;
	actions->active_track = FALSE;
	actions->playing = FALSE;
	actions->after_done = FALSE;
	track_clear(&actions->track);
}

void song_change_actions_free(SongChangeActions *actions)
{
	if (!actions)
		return;
	song_change_actions_stop(actions);
	g_free(actions->cmd_line);
	g_free(actions->cmd_line_after);
	g_free(actions->cmd_line_end);
	g_free(actions);
}
