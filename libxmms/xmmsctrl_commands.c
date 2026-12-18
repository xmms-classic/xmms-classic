/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2004  Peter Alm, Mikael Alm, Olle Hallnas,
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
#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <glib.h>
#include <string.h>
#include "xmmsctrl.h"
#include "ctrlproto.h"
#include "xmmsctrl_internal.h"

void xmms_remote_play_files(int session, GList * list)
{
	g_return_if_fail(list != NULL);

	xmms_remote_playlist_clear(session);
	xmms_remote_add_files(session, list);
	xmms_remote_play(session);
}

void xmms_remote_playlist_delete(int session, int pos)
{
	xmms_ctrl_client_send_guint32(session, CMD_PLAYLIST_DELETE, pos);
}

void xmms_remote_play(int session)
{
	xmms_ctrl_client_cmd(session, CMD_PLAY);
}

void xmms_remote_pause(int session)
{
	xmms_ctrl_client_cmd(session, CMD_PAUSE);
}

void xmms_remote_stop(int session)
{
	xmms_ctrl_client_cmd(session, CMD_STOP);
}

void xmms_remote_play_pause(int session)
{
	xmms_ctrl_client_cmd(session, CMD_PLAY_PAUSE);
}

gboolean xmms_remote_is_playing(int session)
{
	return xmms_ctrl_client_get_gboolean(session, CMD_IS_PLAYING);
}

gboolean xmms_remote_is_paused(int session)
{
	return xmms_ctrl_client_get_gboolean(session, CMD_IS_PAUSED);
}

gint xmms_remote_get_playlist_pos(int session)
{
	return xmms_ctrl_client_get_gint(session, CMD_GET_PLAYLIST_POS);
}

void xmms_remote_set_playlist_pos(int session, int pos)
{
	xmms_ctrl_client_send_guint32(session, CMD_SET_PLAYLIST_POS, pos);
}

gint xmms_remote_get_playlist_length(int session)
{
	return xmms_ctrl_client_get_gint(session, CMD_GET_PLAYLIST_LENGTH);
}

void xmms_remote_playlist_clear(int session)
{
	xmms_ctrl_client_cmd(session, CMD_PLAYLIST_CLEAR);
}

void xmms_remote_playqueue_add(gint session, gint pos)
{
	xmms_ctrl_client_send_guint32(session, CMD_PLAYQUEUE_ADD, pos);
}

void xmms_remote_playqueue_remove(gint session, gint pos)
{
	xmms_ctrl_client_send_guint32(session, CMD_PLAYQUEUE_REMOVE, pos);
}

void xmms_remote_playqueue_clear(gint session)
{
	xmms_ctrl_client_cmd(session, CMD_PLAYQUEUE_CLEAR);
}

gint xmms_remote_get_playqueue_length(gint session)
{
	return xmms_ctrl_client_get_gint(session, CMD_GET_PLAYQUEUE_LENGTH);
}

gint xmms_remote_get_playqueue_pos_from_playlist_pos(gint session, gint pos)
{
	return xmms_ctrl_client_get_gint_pos(session, CMD_GET_PLAYQUEUE_POS_FROM_PLAYLIST_POS, pos);
}

gint xmms_remote_get_playlist_pos_from_playqueue_pos(gint session, gint pos)
{
	return xmms_ctrl_client_get_gint_pos(session, CMD_GET_PLAYLIST_POS_FROM_PLAYQUEUE_POS, pos);
}

int xmms_remote_get_output_time(int session)
{
	return xmms_ctrl_client_get_gint(session, CMD_GET_OUTPUT_TIME);
}

void xmms_remote_jump_to_time(int session, int pos)
{
	xmms_ctrl_client_send_guint32(session, CMD_JUMP_TO_TIME, pos);
}

void xmms_remote_pl_win_toggle(int session, gboolean show)
{
	xmms_ctrl_client_send_boolean(session, CMD_PL_WIN_TOGGLE, show);
}

void xmms_remote_eq_win_toggle(int session, gboolean show)
{
	xmms_ctrl_client_send_boolean(session, CMD_EQ_WIN_TOGGLE, show);
}

void xmms_remote_main_win_toggle(int session, gboolean show)
{
	xmms_ctrl_client_send_boolean(session, CMD_MAIN_WIN_TOGGLE, show);
}

void xmms_remote_show_all_windows(int session)
{
	xmms_ctrl_client_cmd(session, CMD_SHOW_ALL_WINDOWS);
}

void xmms_remote_show_skinned_windows(int session)
{
	xmms_ctrl_client_cmd(session, CMD_SHOW_SKINNED_WINDOWS);
}

gboolean xmms_remote_is_main_win(int session)
{
	return xmms_ctrl_client_get_gboolean(session, CMD_IS_MAIN_WIN);
}

gboolean xmms_remote_is_pl_win(int session)
{
	return xmms_ctrl_client_get_gboolean(session, CMD_IS_PL_WIN);
}

gboolean xmms_remote_is_eq_win(int session)
{
	return xmms_ctrl_client_get_gboolean(session, CMD_IS_EQ_WIN);
}

void xmms_remote_show_prefs_box(int session)
{
	xmms_ctrl_client_cmd(session, CMD_SHOW_PREFS_BOX);
}

void xmms_remote_toggle_aot(int session, gboolean ontop)
{
	xmms_ctrl_client_send_boolean(session, CMD_TOGGLE_AOT, ontop);
}

void xmms_remote_show_about_box(int session)
{
	xmms_ctrl_client_cmd(session, CMD_SHOW_ABOUT_BOX);
}

void xmms_remote_eject(int session)
{
	xmms_ctrl_client_cmd(session, CMD_EJECT);
}

void xmms_remote_playlist_prev(int session)
{
	xmms_ctrl_client_cmd(session, CMD_PLAYLIST_PREV);
}

void xmms_remote_playlist_next(int session)
{
	xmms_ctrl_client_cmd(session, CMD_PLAYLIST_NEXT);
}

void xmms_remote_playlist_add_url_string(int session, char * string)
{
	g_return_if_fail(string != NULL);
	xmms_ctrl_client_send_string(session, CMD_PLAYLIST_ADD_URL_STRING, string);
}

void xmms_remote_playlist_ins_url_string(int session, char * string, int pos)
{
	int size;
	char *packet;

	g_return_if_fail(string != NULL);

	size = strlen(string) + 1 + sizeof(int);

	packet = g_malloc0(size);
	*((int *) packet) = pos;
	strcpy(packet + sizeof(int), string);
	xmms_ctrl_client_request(session, CMD_PLAYLIST_INS_URL_STRING, packet,
				 size, NULL, NULL);
	g_free(packet);
}

gboolean xmms_remote_is_running(int session)
{
	return xmms_ctrl_client_cmd(session, CMD_PING);
}

void xmms_remote_toggle_repeat(int session)
{
	xmms_ctrl_client_cmd(session, CMD_TOGGLE_REPEAT);
}

void xmms_remote_toggle_shuffle(int session)
{
	xmms_ctrl_client_cmd(session, CMD_TOGGLE_SHUFFLE);
}

void xmms_remote_toggle_advance(int session)
{
	xmms_ctrl_client_cmd(session, CMD_TOGGLE_ADVANCE);
}

gboolean xmms_remote_is_repeat(gint session)
{
	return xmms_ctrl_client_get_gboolean(session, CMD_IS_REPEAT);
}

gboolean xmms_remote_is_shuffle(gint session)
{
	return xmms_ctrl_client_get_gboolean(session, CMD_IS_SHUFFLE);
}

gboolean xmms_remote_is_advance(gint session)
{
	return xmms_ctrl_client_get_gboolean(session, CMD_IS_ADVANCE);
}

void xmms_remote_quit(int session)
{
	xmms_ctrl_client_request(session, CMD_QUIT, NULL, 0, NULL, NULL);
}
