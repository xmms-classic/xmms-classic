/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2003  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 1999-2003  Haavard Kvaalen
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
#include "xmms.h"
#include "controlsocket_internal.h"
#include "control_backend.h"
#include "control_server.h"
#include "libxmms/xmmsctrl.h"
#include "libxmms/xmmsctrl_internal.h"

static gint session_id = 0;
static gint ctrl_fd = 0;
static gchar *socket_name;

static void *ctrlsocket_func(void *);
static pthread_t ctrlsocket_thread;
static gboolean going = TRUE, started = FALSE;

static GList *packet_list;
static pthread_mutex_t packet_list_mutex = PTHREAD_MUTEX_INITIALIZER, start_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t start_cond = PTHREAD_COND_INITIALIZER;
static pthread_cond_t packet_drained_cond = PTHREAD_COND_INITIALIZER;
static gboolean main_thread_dispatching = FALSE;

gboolean setup_ctrlsocket(void)
{
	struct sockaddr_un saddr;
	gboolean retval = FALSE;
	gsize saddr_len;
	gint i;

	if ((ctrl_fd = socket(AF_UNIX, SOCK_STREAM, 0)) != -1)
	{
		for (i = 0;; i++)
		{
			saddr_len = xmms_ctrl_socket_address(i, &saddr);
			if (!xmms_remote_is_running(i))
			{
				if (!xmms_ctrl_socket_is_abstract() &&
				    unlink(saddr.sun_path) == -1 && errno != ENOENT)
				{
					g_critical("setup_ctrlsocket(): Failed to unlink %s (Error: %s)",
						   saddr.sun_path, strerror(errno));
				}
			}
			else
			{
				if (cfg.allow_multiple_instances)
					continue;
				break;
			}
			if (saddr_len > 0 &&
			    bind(ctrl_fd, (struct sockaddr *) &saddr, saddr_len) != -1 &&
			    listen(ctrl_fd, 100) != -1)
			{
				session_id = i;
				going = TRUE;
				ctrlsocket_backend_init();

				pthread_create(&ctrlsocket_thread, NULL, ctrlsocket_func, NULL);
				socket_name = xmms_ctrl_socket_is_abstract() ?
					NULL : g_strdup(saddr.sun_path);
				retval = TRUE;
				break;
			}
			g_critical("setup_ctrlsocket(): Failed to bind or listen on %s (Error: %s)",
				   saddr.sun_path[0] ? saddr.sun_path
						     : saddr.sun_path + 1,
				   strerror(errno));
			break;
		}
	}
	else
		g_critical("setup_ctrlsocket(): Failed to open socket: %s",
			   strerror(errno));

	if (!retval && ctrl_fd != -1)
	{
		close(ctrl_fd);
		ctrl_fd = 0;
	}
	return retval;
}

gint ctrlsocket_get_session_id(void)
{
	return session_id;
}
void cleanup_ctrlsocket(void)
{
	if (ctrl_fd)
	{
		GList *node, *next;

		pthread_mutex_lock(&start_mutex);
		going = FALSE;
		pthread_cond_signal(&start_cond);
		pthread_mutex_unlock(&start_mutex);
		pthread_mutex_lock(&packet_list_mutex);
		for (node = packet_list; node; node = next)
		{
			PacketNode *pkt = node->data;
			next = g_list_next(node);
			if (pkt->deferred_ack)
			{
				close(pkt->fd);
				packet_list = g_list_remove_link(packet_list, node);
				g_list_free_1(node);
			}
		}
		pthread_cond_broadcast(&packet_drained_cond);
		pthread_mutex_unlock(&packet_list_mutex);
		pthread_join(ctrlsocket_thread, NULL);
		ctrlsocket_backend_shutdown();
		close(ctrl_fd);
		if (socket_name)
			unlink(socket_name);
		g_free(socket_name);
		ctrl_fd = 0;
		pthread_mutex_lock(&packet_list_mutex);
		for (node = packet_list; node; node = next)
		{
			PacketNode *pkt = node->data;
			next = g_list_next(node);
			if (pkt->data)
				g_free(pkt->data);
			g_free(pkt);
		}
		g_list_free(packet_list);
		packet_list = NULL;
		pthread_mutex_unlock(&packet_list_mutex);
	}
}
void start_ctrlsocket(void)
{
	pthread_mutex_lock(&start_mutex);
	started = TRUE;
	pthread_cond_signal(&start_cond);
	pthread_mutex_unlock(&start_mutex);
}

static void ctrl_write_gint(gint fd, gint val)
{
	xmms_ctrl_send_reply(fd, &val, sizeof (gint));
}

static void ctrl_write_gfloat(gint fd, gfloat val)
{
	xmms_ctrl_send_reply(fd, &val, sizeof (gfloat));
}

static void ctrl_write_gboolean(gint fd, gboolean value)
{
	xmms_ctrl_send_reply(fd, &value, sizeof (gboolean));
}

static void ctrl_write_string(gint fd, gchar * string)
{
	xmms_ctrl_send_reply(fd, string, string ? strlen(string) + 1 : 0);
}

static void ctrl_ack_packet(PacketNode * pkt)
{
	xmms_ctrl_send_ack(pkt->fd);
	close(pkt->fd);
	if (pkt->data)
		g_free(pkt->data);
	g_free(pkt);
}

void *ctrlsocket_func(void *arg)
{
	fd_set set;
	struct timeval tv;
	struct sockaddr_un saddr;
	gint fd, b, i;
	guint32 v[2], info[3];
	PacketNode *pkt;
	gint len;
	gfloat fval[11];

	pthread_mutex_lock(&start_mutex);
	while (!started && going)
		pthread_cond_wait(&start_cond, &start_mutex);
	pthread_mutex_unlock(&start_mutex);

	while (going)
	{
		ctrlsocket_backend_reap();
		FD_ZERO(&set);
		FD_SET(ctrl_fd, &set);
		tv.tv_sec = 0;
		tv.tv_usec = 100000;
		len = sizeof (saddr);
		if ((select(ctrl_fd + 1, &set, NULL, NULL, &tv) <= 0) ||
		    ((fd = accept(ctrl_fd, (struct sockaddr *) &saddr, &len)) == -1))
			continue;

		pkt = g_malloc0(sizeof (PacketNode));
		if (!xmms_ctrl_recv_request(fd, &pkt->hdr, &pkt->data))
		{
			close(fd);
			g_free(pkt);
			g_warning("ctrlsocket_func(): Incomplete control "
				  "packet dropped");
			continue;
		}
		pkt->fd = fd;
		if (pkt->hdr.command == CMD_VIS_FRAME)
		{
			xmms_ctrl_handle_packet(ctrlsocket_backend(), NULL,
						pkt->fd, pkt->hdr.command,
						pkt->data,
						pkt->hdr.data_length);
			close(pkt->fd);
			g_free(pkt->data);
			g_free(pkt);
			continue;
		}
		if (xmms_ctrl_server_handles(pkt->hdr.command))
		{
			if (xmms_ctrl_registration_command(pkt->hdr.command))
			{
				if (ctrlsocket_handle_registration(pkt) !=
				    XMMS_CTRL_SERVE_KEEP_OPEN)
					close(pkt->fd);
				g_free(pkt->data);
				g_free(pkt);
				continue;
			}
			pthread_mutex_lock(&packet_list_mutex);
			if (!going)
			{
				pthread_mutex_unlock(&packet_list_mutex);
				close(pkt->fd);
				g_free(pkt->data);
				g_free(pkt);
				continue;
			}
			pkt->deferred_ack = TRUE;
			packet_list = g_list_append(packet_list, pkt);
			while (g_list_find(packet_list, pkt))
				pthread_cond_wait(&packet_drained_cond,
						  &packet_list_mutex);
			pthread_mutex_unlock(&packet_list_mutex);
			continue;
		}
		switch (pkt->hdr.command)
		{
			case CMD_GET_VERSION:
				ctrl_write_gint(pkt->fd, 0x09a3);
				ctrl_ack_packet(pkt);
				break;
			case CMD_IS_PLAYING:
				ctrl_write_gboolean(pkt->fd, get_input_playing());
				ctrl_ack_packet(pkt);
				break;
			case CMD_IS_PAUSED:
				ctrl_write_gboolean(pkt->fd, get_input_paused());
				ctrl_ack_packet(pkt);
				break;
			case CMD_GET_PLAYLIST_POS:
				ctrl_write_gint(pkt->fd, get_playlist_position());
				ctrl_ack_packet(pkt);
				break;
			case CMD_GET_PLAYLIST_LENGTH:
				ctrl_write_gint(pkt->fd, get_playlist_length());
				ctrl_ack_packet(pkt);
				break;
			case CMD_GET_OUTPUT_TIME:
			{
				int time = input_get_time();
				if (time > 0)
					ctrl_write_gint(pkt->fd, time);
				else
					ctrl_write_gint(pkt->fd, 0);
				ctrl_ack_packet(pkt);
				break;
			}
			case CMD_GET_VOLUME:
				input_get_volume(&v[0], &v[1]);
				xmms_ctrl_send_reply(pkt->fd, v, sizeof (v));
				ctrl_ack_packet(pkt);
				break;
			case CMD_GET_BALANCE:
				input_get_volume(&v[0], &v[1]);
				if (v[0] > v[1])
					b = -100 + ((v[1] * 100) / v[0]);
				else if (v[1] > v[0])
					b = 100 - ((v[0] * 100) / v[1]);
				else
					b = 0;
				ctrl_write_gint(pkt->fd, b);
				ctrl_ack_packet(pkt);
				break;
			case CMD_GET_SKIN:
				ctrl_write_string(pkt->fd, skin->path);
				ctrl_ack_packet(pkt);
				break;
			case CMD_GET_PLAYLIST_FILE:
				if (pkt->data)
				{
					gchar *filename;
					filename = playlist_get_filename(*((guint32 *) pkt->data));
					ctrl_write_string(pkt->fd, filename);
					g_free(filename);
				}
				else
					ctrl_write_string(pkt->fd, NULL);
				ctrl_ack_packet(pkt);
				break;
			case CMD_GET_PLAYLIST_TITLE:
				if (pkt->data)
				{
					gchar *title;
					title = playlist_get_songtitle(*((guint32 *) pkt->data));
					ctrl_write_string(pkt->fd, title);
					g_free(title);
				}
				else
					ctrl_write_string(pkt->fd, NULL);
				ctrl_ack_packet(pkt);
				break;
			case CMD_GET_PLAYLIST_TIME:
				if (pkt->data)
					ctrl_write_gint(pkt->fd, playlist_get_songtime(*((guint32 *) pkt->data)));
				else
					ctrl_write_gint(pkt->fd, -1);

				ctrl_ack_packet(pkt);
				break;
			case CMD_GET_INFO:
			{
				int rate, freq, chn;
				mainwin_get_song_info(&rate, &freq, &chn);
				info[0] = rate;
				info[1] = freq;
				info[2] = chn;
				xmms_ctrl_send_reply(pkt->fd, info, 3 * sizeof (gint));
				ctrl_ack_packet(pkt);
				break;
			}
			case CMD_GET_EQ_DATA:
			case CMD_SET_EQ_DATA:
				ctrl_ack_packet(pkt);
				break;
			case CMD_PING:
				ctrl_ack_packet(pkt);
				break;
			case CMD_PLAYLIST_ADD:
			case CMD_PLAYLIST_ADD_URL_STRING:
			case CMD_PLAYLIST_INS_URL_STRING:
			case CMD_PLAYLIST_DELETE:
			case CMD_PLAYLIST_CLEAR:
				pthread_mutex_lock(&packet_list_mutex);
				if (!going)
				{
					ctrl_ack_packet(pkt);
					pthread_mutex_unlock(&packet_list_mutex);
					break;
				}
				pkt->deferred_ack = TRUE;
				packet_list = g_list_append(packet_list, pkt);
				if (!main_thread_dispatching)
				{
					packet_list = g_list_remove(packet_list,
								 pkt);
					run_deferred_command(pkt);
					ctrl_ack_packet(pkt);
					pthread_mutex_unlock(&packet_list_mutex);
					break;
				}
				while (g_list_find(packet_list, pkt))
					pthread_cond_wait(&packet_drained_cond,
							  &packet_list_mutex);
				pthread_mutex_unlock(&packet_list_mutex);
				if (pkt->data)
					g_free(pkt->data);
				g_free(pkt);
				break;
			case CMD_IS_MAIN_WIN:
				ctrl_write_gboolean(pkt->fd, cfg.player_visible);
				ctrl_ack_packet(pkt);
				break;
			case CMD_IS_PL_WIN:
				ctrl_write_gboolean(pkt->fd, cfg.playlist_visible);
				ctrl_ack_packet(pkt);
				break;
			case CMD_IS_EQ_WIN:
				ctrl_write_gboolean(pkt->fd, cfg.equalizer_visible);
				ctrl_ack_packet(pkt);
				break;
			case CMD_IS_REPEAT:
				ctrl_write_gboolean(pkt->fd, cfg.repeat);
				ctrl_ack_packet(pkt);
				break;
			case CMD_IS_SHUFFLE:
				ctrl_write_gboolean(pkt->fd, cfg.shuffle);
				ctrl_ack_packet(pkt);
				break;
			case CMD_IS_ADVANCE:
				ctrl_write_gboolean(pkt->fd, !cfg.no_playlist_advance);
				ctrl_ack_packet(pkt);
				break;
			case CMD_GET_EQ:
				fval[0] = equalizerwin_get_preamp();
				for(i = 0; i < 10; i++)
					fval[i + 1] = equalizerwin_get_band(i);
				xmms_ctrl_send_reply(pkt->fd, fval, 11 * sizeof(gfloat));
				ctrl_ack_packet(pkt);
				break;
			case CMD_GET_EQ_PREAMP:
				ctrl_write_gfloat(pkt->fd, equalizerwin_get_preamp());
				ctrl_ack_packet(pkt);
				break;
			case CMD_GET_EQ_BAND:
				i = *((guint32 *) pkt->data);
				ctrl_write_gfloat(pkt->fd, equalizerwin_get_band(i));
				ctrl_ack_packet(pkt);
				break;
			case CMD_GET_PLAYQUEUE_LENGTH:
				ctrl_write_gint(pkt->fd, get_playlist_queue_length());
				ctrl_ack_packet(pkt);
				break;
			case CMD_GET_PLAYQUEUE_POS_FROM_PLAYLIST_POS:
				i = *((guint32 *) pkt->data);
				ctrl_write_gint(pkt->fd, playlist_get_playqueue_position_from_playlist_position(i));
				ctrl_ack_packet(pkt);
				break;
			case CMD_GET_PLAYLIST_POS_FROM_PLAYQUEUE_POS:
				i = *((guint32 *) pkt->data);
				ctrl_write_gint(pkt->fd, playlist_get_playlist_position_from_playqueue_position(i));
				ctrl_ack_packet(pkt);
				break;
			default:
				pthread_mutex_lock(&packet_list_mutex);
				packet_list = g_list_append(packet_list, pkt);
				xmms_ctrl_send_ack(pkt->fd);
				close(pkt->fd);
				pthread_mutex_unlock(&packet_list_mutex);
				break;
		}
	}
	pthread_exit(NULL);
}

void check_ctrlsocket(void)
{
	GList *pkt_list, *next;
	PacketNode *pkt;
	gboolean quit_requested;

	pthread_mutex_lock(&packet_list_mutex);
	main_thread_dispatching = TRUE;
	for (pkt_list = packet_list; pkt_list; pkt_list = next)
	{
		pkt = pkt_list->data;
		next = g_list_next(pkt_list);
		packet_list = g_list_remove_link(packet_list, pkt_list);
		g_list_free_1(pkt_list);
		quit_requested = ctrlsocket_run_packet(pkt);
		if (pkt->deferred_ack)
		{
			if (!pkt->replied)
				xmms_ctrl_send_ack(pkt->fd);
			close(pkt->fd);
		}
		else
		{
			if (pkt->data)
				g_free(pkt->data);
			g_free(pkt);
		}
		if (quit_requested)
		{
			pthread_cond_broadcast(&packet_drained_cond);
			pthread_mutex_unlock(&packet_list_mutex);
			mainwin_quit_cb();
			return;
		}
	}
	pthread_cond_broadcast(&packet_drained_cond);
	pthread_mutex_unlock(&packet_list_mutex);
}
