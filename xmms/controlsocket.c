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
#include "control_reactor.h"
#include "control_reply.h"
#include "control_server.h"
#include "libxmms/xmmsctrl.h"
#include "libxmms/xmmsctrl_internal.h"

static gint session_id = 0;
static gint ctrl_fd = 0;
static gchar *socket_name;
static XmmsCtrlReactor *ctrl_reactor;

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
				ctrl_reactor = xmms_ctrl_reactor_new(XMMS_CTRL_REQUEST_TIMEOUT_MS);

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
			if (pkt->fd >= 0)
			{
				close(pkt->fd);
				packet_list = g_list_remove_link(packet_list, node);
				g_list_free_1(node);
				if (pkt->data)
					g_free(pkt->data);
				g_free(pkt);
			}
		}
		pthread_mutex_unlock(&packet_list_mutex);
		pthread_join(ctrlsocket_thread, NULL);
		xmms_ctrl_reactor_free(ctrl_reactor);
		ctrl_reactor = NULL;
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
			if (pkt->fd >= 0)
				close(pkt->fd);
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

static void ctrlsocket_serve_request(gint fd, const ClientPktHeader *hdr,
				    gpointer data, gpointer user_data)
{
	XmmsCtrlOutbox *outbox = user_data;
	PacketNode *pkt;
	guint32 v[2], info[3];
	gint b, i;
	gfloat fval[11];
	GByteArray *reply;

	pkt = g_malloc0(sizeof (PacketNode));
	pkt->hdr = *hdr;
	pkt->data = data;
	pkt->fd = fd;
	if (pkt->hdr.command == CMD_VIS_FRAME)
	{
		reply = NULL;
		xmms_ctrl_process_packet(ctrlsocket_backend(), NULL, pkt->fd,
					 pkt->hdr.command, pkt->data,
					 pkt->hdr.data_length, &reply);
		if (reply)
			xmms_ctrl_packet_finish_reply(pkt, outbox, reply, FALSE, FALSE);
		else
		{
			close(pkt->fd);
			if (pkt->data)
				g_free(pkt->data);
			g_free(pkt);
		}
		return;
	}
	if (xmms_ctrl_server_handles(pkt->hdr.command))
	{
		if (xmms_ctrl_registration_command(pkt->hdr.command))
		{
			XmmsCtrlServeResult result;
			gboolean keep_open;

			reply = NULL;
			result = ctrlsocket_handle_registration(pkt, &reply);
			keep_open = result == XMMS_CTRL_SERVE_KEEP_OPEN;
			if (reply)
				xmms_ctrl_packet_finish_reply(pkt, outbox, reply, FALSE, keep_open);
			else
			{
				if (!keep_open)
					close(pkt->fd);
				if (pkt->data)
					g_free(pkt->data);
				g_free(pkt);
			}
			return;
		}
		pthread_mutex_lock(&packet_list_mutex);
		if (!going)
		{
			gint queued_fd = pkt->fd;

			pthread_mutex_unlock(&packet_list_mutex);
			close(queued_fd);
			if (pkt->data)
				g_free(pkt->data);
			g_free(pkt);
			return;
		}
		packet_list = g_list_append(packet_list, pkt);
		pthread_mutex_unlock(&packet_list_mutex);
		return;
	}
	switch (pkt->hdr.command)
	{
		case CMD_GET_VERSION:
			xmms_ctrl_packet_finish_gint(pkt, outbox, 0x09a3);
			break;
		case CMD_IS_PLAYING:
			xmms_ctrl_packet_finish_gboolean(pkt, outbox, get_input_playing());
			break;
		case CMD_IS_PAUSED:
			xmms_ctrl_packet_finish_gboolean(pkt, outbox, get_input_paused());
			break;
		case CMD_GET_PLAYLIST_POS:
			xmms_ctrl_packet_finish_gint(pkt, outbox, get_playlist_position());
			break;
		case CMD_GET_PLAYLIST_LENGTH:
			xmms_ctrl_packet_finish_gint(pkt, outbox, get_playlist_length());
			break;
		case CMD_GET_OUTPUT_TIME:
		{
			int time = input_get_time();

			xmms_ctrl_packet_finish_gint(pkt, outbox, time > 0 ? time : 0);
			break;
		}
		case CMD_GET_VOLUME:
			input_get_volume(&v[0], &v[1]);
			xmms_ctrl_packet_finish_bytes(pkt, outbox, v, sizeof (v));
			break;
		case CMD_GET_BALANCE:
			input_get_volume(&v[0], &v[1]);
			if (v[0] > v[1])
				b = -100 + ((v[1] * 100) / v[0]);
			else if (v[1] > v[0])
				b = 100 - ((v[0] * 100) / v[1]);
			else
				b = 0;
			xmms_ctrl_packet_finish_gint(pkt, outbox, b);
			break;
		case CMD_GET_SKIN:
			xmms_ctrl_packet_finish_string(pkt, outbox, skin->path);
			break;
		case CMD_GET_PLAYLIST_FILE:
			if (pkt->data)
			{
				gchar *filename;

				filename = playlist_get_filename(*((guint32 *) pkt->data));
				xmms_ctrl_packet_finish_string(pkt, outbox, filename);
				g_free(filename);
			}
			else
				xmms_ctrl_packet_finish_string(pkt, outbox, NULL);
			break;
		case CMD_GET_PLAYLIST_TITLE:
			if (pkt->data)
			{
				gchar *title;

				title = playlist_get_songtitle(*((guint32 *) pkt->data));
				xmms_ctrl_packet_finish_string(pkt, outbox, title);
				g_free(title);
			}
			else
				xmms_ctrl_packet_finish_string(pkt, outbox, NULL);
			break;
		case CMD_GET_PLAYLIST_TIME:
			if (pkt->data)
				xmms_ctrl_packet_finish_gint(pkt, outbox, playlist_get_songtime(*((guint32 *) pkt->data)));
			else
				xmms_ctrl_packet_finish_gint(pkt, outbox, -1);
			break;
		case CMD_GET_INFO:
		{
			int rate, freq, chn;

			mainwin_get_song_info(&rate, &freq, &chn);
			info[0] = rate;
			info[1] = freq;
			info[2] = chn;
			xmms_ctrl_packet_finish_bytes(pkt, outbox, info, 3 * sizeof (gint));
			break;
		}
		case CMD_GET_EQ_DATA:
		case CMD_SET_EQ_DATA:
		case CMD_PING:
			xmms_ctrl_packet_finish_ack(pkt, outbox);
			break;
		case CMD_PLAYLIST_ADD:
		case CMD_PLAYLIST_ADD_URL_STRING:
		case CMD_PLAYLIST_INS_URL_STRING:
		case CMD_PLAYLIST_DELETE:
		case CMD_PLAYLIST_CLEAR:
		{
			gint queued_fd = pkt->fd;
			gboolean ack_here = FALSE;

			pthread_mutex_lock(&packet_list_mutex);
			if (!going)
				ack_here = TRUE;
			else if (!main_thread_dispatching)
			{
				run_deferred_command(pkt);
				ack_here = TRUE;
			}
			else
				packet_list = g_list_append(packet_list, pkt);
			pthread_mutex_unlock(&packet_list_mutex);
			if (ack_here)
			{
				xmms_ctrl_outbox_queue_ack(outbox, queued_fd,
							   FALSE);
				pkt->fd = -1;
				xmms_ctrl_packet_free(pkt);
			}
			break;
		}
		case CMD_IS_MAIN_WIN:
			xmms_ctrl_packet_finish_gboolean(pkt, outbox, cfg.player_visible);
			break;
		case CMD_IS_PL_WIN:
			xmms_ctrl_packet_finish_gboolean(pkt, outbox, cfg.playlist_visible);
			break;
		case CMD_IS_EQ_WIN:
			xmms_ctrl_packet_finish_gboolean(pkt, outbox, cfg.equalizer_visible);
			break;
		case CMD_IS_REPEAT:
			xmms_ctrl_packet_finish_gboolean(pkt, outbox, cfg.repeat);
			break;
		case CMD_IS_SHUFFLE:
			xmms_ctrl_packet_finish_gboolean(pkt, outbox, cfg.shuffle);
			break;
		case CMD_IS_ADVANCE:
			xmms_ctrl_packet_finish_gboolean(pkt, outbox, !cfg.no_playlist_advance);
			break;
		case CMD_GET_EQ:
			fval[0] = equalizerwin_get_preamp();
			for(i = 0; i < 10; i++)
				fval[i + 1] = equalizerwin_get_band(i);
			xmms_ctrl_packet_finish_bytes(pkt, outbox, fval, 11 * sizeof(gfloat));
			break;
		case CMD_GET_EQ_PREAMP:
			xmms_ctrl_packet_finish_gfloat(pkt, outbox, equalizerwin_get_preamp());
			break;
		case CMD_GET_EQ_BAND:
			i = *((guint32 *) pkt->data);
			xmms_ctrl_packet_finish_gfloat(pkt, outbox, equalizerwin_get_band(i));
			break;
		case CMD_GET_PLAYQUEUE_LENGTH:
			xmms_ctrl_packet_finish_gint(pkt, outbox, get_playlist_queue_length());
			break;
		case CMD_GET_PLAYQUEUE_POS_FROM_PLAYLIST_POS:
			i = *((guint32 *) pkt->data);
			xmms_ctrl_packet_finish_gint(pkt, outbox, playlist_get_playqueue_position_from_playlist_position(i));
			break;
		case CMD_GET_PLAYLIST_POS_FROM_PLAYQUEUE_POS:
			i = *((guint32 *) pkt->data);
			xmms_ctrl_packet_finish_gint(pkt, outbox, playlist_get_playlist_position_from_playqueue_position(i));
			break;
		default:
		{
			gint queued_fd = pkt->fd;

			pkt->fd = -1;
			pthread_mutex_lock(&packet_list_mutex);
			packet_list = g_list_append(packet_list, pkt);
			pthread_mutex_unlock(&packet_list_mutex);
			xmms_ctrl_outbox_queue_ack(outbox, queued_fd, FALSE);
			break;
		}
	}
}

void *ctrlsocket_func(void *arg)
{
	gint result;

	(void) arg;
	pthread_mutex_lock(&start_mutex);
	while (!started && going)
		pthread_cond_wait(&start_cond, &start_mutex);
	pthread_mutex_unlock(&start_mutex);

	while (going)
	{
		ctrlsocket_backend_reap();
		result = xmms_ctrl_reactor_poll(ctrl_reactor, ctrl_fd, 50, ctrlsocket_serve_request, xmms_ctrl_reactor_outbox(ctrl_reactor));
		if (result < 0 && errno != EINTR)
			g_warning("ctrlsocket_func(): Control socket poll failed: %s",
				  strerror(errno));
	}
	pthread_exit(NULL);
}

void check_ctrlsocket(void)
{
	GList *pkt_list, *next;
	PacketNode *pkt;
	XmmsCtrlOutbox *outbox;
	gboolean quit_requested;

	outbox = ctrl_reactor ? xmms_ctrl_reactor_outbox(ctrl_reactor) : NULL;
	pthread_mutex_lock(&packet_list_mutex);
	main_thread_dispatching = TRUE;
	for (pkt_list = packet_list; pkt_list; pkt_list = next)
	{
		pkt = pkt_list->data;
		next = g_list_next(pkt_list);
		packet_list = g_list_remove_link(packet_list, pkt_list);
		g_list_free_1(pkt_list);
		quit_requested = FALSE;
		if (xmms_ctrl_server_handles(pkt->hdr.command))
		{
			GByteArray *reply = NULL;
			XmmsCtrlServeResult result;
			gboolean keep_open;
			gint queued_fd = pkt->fd;

			pkt->fd = -1;
			result = ctrlsocket_run_extended(pkt, &reply);
			keep_open = result == XMMS_CTRL_SERVE_KEEP_OPEN;
			if (reply)
			{
				xmms_ctrl_outbox_queue_reply(outbox, queued_fd,
							     reply->data,
							     reply->len,
							     FALSE, keep_open);
				g_byte_array_free(reply, TRUE);
			}
			else if (!keep_open)
				close(queued_fd);
		}
		else
		{
			quit_requested = ctrlsocket_run_packet(pkt);
			if (pkt->fd >= 0)
			{
				gint queued_fd = pkt->fd;

				pkt->fd = -1;
				xmms_ctrl_outbox_queue_ack(outbox, queued_fd,
							   FALSE);
			}
		}
		if (pkt->data)
			g_free(pkt->data);
		g_free(pkt);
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
