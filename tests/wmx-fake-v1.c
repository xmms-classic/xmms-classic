#include "wmx-fake-server.h"
#include "wmx-fake-server-internal.h"

#include <string.h>

static gboolean is_mutating_command(guint16 command)
{
	switch (command)
	{
	case CMD_PLAY:
	case CMD_PAUSE:
	case CMD_STOP:
	case CMD_EJECT:
	case CMD_PLAYLIST_PREV:
	case CMD_PLAYLIST_NEXT:
	case CMD_SET_VOLUME:
	case CMD_JUMP_TO_TIME:
	case CMD_MAIN_WIN_TOGGLE:
	case CMD_PL_WIN_TOGGLE:
	case CMD_PLAYLIST_CLEAR:
	case CMD_PLAYLIST_ADD_URL_STRING:
		return TRUE;
	default:
		return FALSE;
	}
}

void wmx_fake_clear_commands_locked(WmxFakeServer *server)
{
	guint i;

	for (i = 0; i < server->commands->len; i++)
	{
		WmxFakeCommand *command = &g_array_index(server->commands,
							 WmxFakeCommand, i);

		g_free(command->text);
	}
	g_array_set_size(server->commands, 0);
}

void wmx_fake_record_command_locked(WmxFakeServer *server, guint16 command,
				  gint value, const gchar *text)
{
	WmxFakeCommand record;

	memset(&record, 0, sizeof (record));
	record.command = command;
	record.value = value;
	record.text = text ? g_strdup(text) : NULL;
	g_array_append_val(server->commands, record);
}

static void reply_gint(gint fd, gint value)
{
	xmms_ctrl_send_reply(fd, &value, sizeof (value));
}

static void reply_boolean(gint fd, gboolean value)
{
	gint number = value ? 1 : 0;

	xmms_ctrl_send_reply(fd, &number, sizeof (number));
}

static void reply_string(gint fd, const gchar *value)
{
	const gchar *text = value ? value : "";

	xmms_ctrl_send_reply(fd, text, (guint32) strlen(text) + 1);
}

void wmx_fake_handle_v1(WmxFakeServer *server, gint fd,
		      const ClientPktHeader *header, gpointer data, gsize length)
{
	gint delay_ms = 0;
	gint value = 0;
	gchar *record_text = NULL;
	(void) length;
	g_mutex_lock(&server->lock);
	if (header->command == CMD_PING)
		server->ping_count++;
	if (is_mutating_command(header->command))
	{
		switch (header->command)
		{
		case CMD_PLAY:
			server->playing = TRUE;
			break;
		case CMD_PAUSE:
			server->playing = FALSE;
			break;
		case CMD_STOP:
		case CMD_EJECT:
			server->playing = FALSE;
			break;
		case CMD_SET_VOLUME:
			if (data && header->data_length == 2 * sizeof (guint32))
			{
				guint32 *volume = data;

				server->volume_left = (gint) volume[0];
				server->volume_right = (gint) volume[1];
				value = (gint) volume[0];
			}
			break;
		case CMD_JUMP_TO_TIME:
			if (data && header->data_length == sizeof (guint32))
				value = (gint) *(guint32 *) data;
			break;
		case CMD_MAIN_WIN_TOGGLE:
			if (data && header->data_length == sizeof (gboolean))
			{
				value = (gint) *(gboolean *) data;
				server->main_win = value != 0;
			}
			break;
		case CMD_PL_WIN_TOGGLE:
			if (data && header->data_length == sizeof (gboolean))
			{
				value = (gint) *(gboolean *) data;
				server->pl_win = value != 0;
			}
			break;
		case CMD_PLAYLIST_ADD_URL_STRING:
			record_text = data ? g_strdup(data) : NULL;
			break;
		default:
			break;
		}
		wmx_fake_record_command_locked(server, header->command, value,
				      record_text);
		g_free(record_text);
		if (server->delay_ms > 0 &&
		    (server->delay_command < 0 ||
		     server->delay_command == header->command))
			delay_ms = server->delay_ms;
	}
	g_mutex_unlock(&server->lock);
	if (delay_ms > 0)
		g_usleep((gulong) delay_ms * 1000);
	switch (header->command)
	{
	case CMD_PING:
		xmms_ctrl_send_ack(fd);
		break;
	case CMD_GET_BALANCE:
		reply_gint(fd, 0);
		break;
	case CMD_GET_VOLUME:
	{
		guint32 volume[2];

		g_mutex_lock(&server->lock);
		volume[0] = (guint32) server->volume_left;
		volume[1] = (guint32) server->volume_right;
		g_mutex_unlock(&server->lock);
		xmms_ctrl_send_reply(fd, volume, sizeof (volume));
		break;
	}
	case CMD_IS_PLAYING:
	{
		gboolean playing;

		g_mutex_lock(&server->lock);
		playing = server->playing;
		g_mutex_unlock(&server->lock);
		reply_boolean(fd, playing);
		break;
	}
	case CMD_IS_PAUSED:
		reply_boolean(fd, FALSE);
		break;
	case CMD_IS_MAIN_WIN:
	{
		gboolean visible;

		g_mutex_lock(&server->lock);
		visible = server->main_win;
		g_mutex_unlock(&server->lock);
		reply_boolean(fd, visible);
		break;
	}
	case CMD_IS_PL_WIN:
	{
		gboolean visible;

		g_mutex_lock(&server->lock);
		visible = server->pl_win;
		g_mutex_unlock(&server->lock);
		reply_boolean(fd, visible);
		break;
	}
	case CMD_GET_PLAYLIST_POS:
	{
		gint pos;

		g_mutex_lock(&server->lock);
		pos = server->playlist_pos;
		g_mutex_unlock(&server->lock);
		reply_gint(fd, pos);
		break;
	}
	case CMD_GET_PLAYLIST_LENGTH:
	{
		gint length_value;

		g_mutex_lock(&server->lock);
		length_value = server->playlist_length;
		g_mutex_unlock(&server->lock);
		reply_gint(fd, length_value);
		break;
	}
	case CMD_GET_PLAYLIST_TIME:
	{
		gint track_ms;

		g_mutex_lock(&server->lock);
		track_ms = server->track_ms;
		g_mutex_unlock(&server->lock);
		reply_gint(fd, track_ms);
		break;
	}
	case CMD_GET_OUTPUT_TIME:
	{
		gint time_ms;

		g_mutex_lock(&server->lock);
		time_ms = server->output_time;
		g_mutex_unlock(&server->lock);
		reply_gint(fd, time_ms);
		break;
	}
	case CMD_GET_PLAYLIST_TITLE:
	{
		gchar title[XMMS_CTRL_PLAYBACK_TITLE_MAX];

		g_mutex_lock(&server->lock);
		g_strlcpy(title, server->title, sizeof (title));
		g_mutex_unlock(&server->lock);
		reply_string(fd, title);
		break;
	}
	case CMD_GET_PLAYLIST_FILE:
		reply_string(fd, "track.mp3");
		break;
	case CMD_SET_VOLUME:
	case CMD_JUMP_TO_TIME:
	case CMD_MAIN_WIN_TOGGLE:
	case CMD_PL_WIN_TOGGLE:
	case CMD_PLAYLIST_CLEAR:
	case CMD_PLAYLIST_ADD_URL_STRING:
	case CMD_PLAY:
	case CMD_PAUSE:
	case CMD_STOP:
	case CMD_EJECT:
	case CMD_PLAYLIST_PREV:
	case CMD_PLAYLIST_NEXT:
	default:
		xmms_ctrl_send_ack(fd);
		break;
	}
}

