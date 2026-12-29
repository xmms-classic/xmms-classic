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
#include "control_dispatch.h"
#include "control_reactor.h"
#include "control_reply.h"
#include "control_server.h"
#include "eq_gain.h"
#include "libxmms/xmmsctrl.h"
#include "libxmms/xmmsctrl_internal.h"

#include <sys/socket.h>

static gint session_id = 0;
static gint ctrl_fd = 0;
static gchar *socket_name;
static XmmsCtrlReactor *ctrl_reactor;

static gfloat ctrlsocket_legacy_gain(gfloat db)
{
	gfloat legacy = 0.0f;

	if (!eq_gain_db_to_legacy(db, &legacy))
		return 0.0f;
	return legacy;
}

static void *ctrlsocket_func(void *);
static void bind_owner_context(void);
static void ctrlsocket_client_closed(gint fd, gpointer user_data);
static gboolean ctrlsocket_stream_active(gint fd, gpointer user_data);
static void ctrlsocket_handle_v2(gint fd, const XmmsCtrlV2FrameHeader *hdr,
				 gpointer data, gpointer user_data);
static pthread_t ctrlsocket_thread;
static gboolean going = TRUE, started = FALSE;
static gboolean shutdown_notified;

static pthread_mutex_t start_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t start_cond = PTHREAD_COND_INITIALIZER;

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
				shutdown_notified = FALSE;
				ctrl_dispatch_reset();
				ctrl_reactor = xmms_ctrl_reactor_new(XMMS_CTRL_REQUEST_TIMEOUT_MS);
				ctrlsocket_backend_init(
					xmms_ctrl_reactor_outbox(ctrl_reactor));
				xmms_ctrl_reactor_set_client_closed(
					ctrl_reactor, ctrlsocket_client_closed,
					NULL);
				xmms_ctrl_reactor_set_v2_handler(
					ctrl_reactor, ctrlsocket_handle_v2,
					xmms_ctrl_reactor_outbox(ctrl_reactor));
				xmms_ctrl_reactor_set_stream_active(
					ctrl_reactor,
					ctrlsocket_stream_active, NULL);
				bind_owner_context();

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

void ctrlsocket_begin_shutdown(void)
{
	if (!ctrl_fd)
		return;
	if (!shutdown_notified)
	{
		ctrlsocket_backend_shutdown_notify();
		shutdown_notified = TRUE;
	}
	ctrl_dispatch_quiesce();
}

void cleanup_ctrlsocket(void)
{
	if (ctrl_fd)
	{
		ctrlsocket_begin_shutdown();
		pthread_mutex_lock(&start_mutex);
		going = FALSE;
		pthread_cond_signal(&start_cond);
		pthread_mutex_unlock(&start_mutex);
		pthread_join(ctrlsocket_thread, NULL);
		ctrl_dispatch_unbind_owner();
		ctrl_dispatch_reset();
		xmms_ctrl_reactor_free(ctrl_reactor);
		ctrl_reactor = NULL;
		ctrlsocket_backend_shutdown();
		close(ctrl_fd);
		if (socket_name)
			unlink(socket_name);
		g_free(socket_name);
		ctrl_fd = 0;
	}
}
void start_ctrlsocket(void)
{
	pthread_mutex_lock(&start_mutex);
	started = TRUE;
	pthread_cond_signal(&start_cond);
	pthread_mutex_unlock(&start_mutex);
}

static gboolean ctrlsocket_reply_inline(PacketNode *pkt,
					XmmsCtrlOutbox *outbox)
{
	guint32 v[2], info[3];
	gint b, i;
	gfloat fval[11];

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
			fval[0] = ctrlsocket_legacy_gain(
				equalizerwin_get_preamp());
			for(i = 0; i < 10; i++)
				fval[i + 1] = ctrlsocket_legacy_gain(
					equalizerwin_get_band(i));
			xmms_ctrl_packet_finish_bytes(pkt, outbox, fval, 11 * sizeof(gfloat));
			break;
		case CMD_GET_EQ_PREAMP:
			xmms_ctrl_packet_finish_gfloat(pkt, outbox,
				ctrlsocket_legacy_gain(
					equalizerwin_get_preamp()));
			break;
		case CMD_GET_EQ_BAND:
			i = *((guint32 *) pkt->data);
			xmms_ctrl_packet_finish_gfloat(pkt, outbox,
				ctrlsocket_legacy_gain(
					equalizerwin_get_band(i)));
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
			return FALSE;
	}
	return TRUE;
}

static const CtrlDispatchOps ctrl_dispatch_ops = {
	.reply_inline = ctrlsocket_reply_inline,
	.serve_extended = ctrlsocket_handle_registration,
	.run_extended = ctrlsocket_run_extended,
	.run_packet = ctrlsocket_run_packet,
	.registration_replied = ctrlsocket_registration_replied,
};

static void ctrlsocket_reject_v2(XmmsCtrlOutbox *outbox, gint fd,
				 const XmmsCtrlV2FrameHeader *hdr)
{
	XmmsCtrlV2FrameHeader reply = {
		XMMS_CTRL_PROTOCOL_VERSION_V2, XMMS_CTRL_V2_FRAME_REPLY,
		XMMS_CTRL_V2_FLAG_REJECTED, hdr->request_id, hdr->command, 0
	};
	GByteArray *frame = NULL;

	if (xmms_ctrl_v2_frame_encode(&reply, NULL, 0, &frame))
	{
		xmms_ctrl_outbox_queue_frame(outbox, fd, frame->data,
					     frame->len, TRUE);
		g_byte_array_free(frame, TRUE);
	}
}

static void ctrlsocket_handle_v2(gint fd, const XmmsCtrlV2FrameHeader *hdr,
				 gpointer data, gpointer user_data)
{
	XmmsCtrlVisStreamRequest request;
	XmmsCtrlOutbox *outbox = user_data;

	if (ctrlsocket_vis_stream_is_active(fd) &&
	    hdr->command != CMD_VIS_STREAM)
	{
		ctrlsocket_backend_client_closed(fd);
		shutdown(fd, SHUT_RDWR);
		g_free(data);
		return;
	}
	if (hdr->command == CMD_VIS_STREAM)
	{
		if (xmms_ctrl_v2_vis_stream_request_decode(data, hdr->length,
							   &request) &&
		    ctrlsocket_vis_stream_subscribe(fd, hdr->request_id,
						    &request))
		{
			g_free(data);
			return;
		}
		ctrlsocket_reject_v2(outbox, fd, hdr);
		g_free(data);
		return;
	}
	ctrl_dispatch_handle_v2(fd, hdr, data, outbox, going,
				&ctrl_dispatch_ops);
}

static void ctrl_quit_cb(gpointer data)
{
	(void) data;
	mainwin_quit_cb();
}

static gboolean ctrlsocket_stream_active(gint fd, gpointer user_data)
{
	(void) user_data;
	return ctrlsocket_vis_stream_is_active(fd);
}

static void ctrlsocket_client_closed(gint fd, gpointer user_data)
{
	(void) user_data;
	ctrlsocket_backend_client_closed(fd);
}

static void bind_owner_context(void)
{
	GMainContext *context;

	if (!ctrl_reactor)
		return;
	context = g_main_context_ref_thread_default();
	ctrl_dispatch_bind_owner(context,
				 xmms_ctrl_reactor_outbox(ctrl_reactor),
				 &ctrl_dispatch_ops, ctrl_quit_cb, NULL);
	g_main_context_unref(context);
}

static void ctrlsocket_serve_request(gint fd, const ClientPktHeader *hdr,
				    gpointer data, gpointer user_data)
{
	XmmsCtrlOutbox *outbox = user_data;

	if (ctrl_dispatch_quiesced())
	{
		close(fd);
		g_free(data);
		return;
	}
	if (hdr->command == CMD_VIS_FRAME)
	{
		PacketNode *pkt = g_malloc0(sizeof (PacketNode));
		GByteArray *reply = NULL;

		pkt->hdr = *hdr;
		pkt->data = data;
		pkt->fd = fd;
		xmms_ctrl_process_packet(ctrlsocket_backend(), NULL, pkt->fd,
					 pkt->hdr.command, pkt->data,
					 pkt->hdr.data_length, &reply);
		if (reply)
		{
			xmms_ctrl_packet_finish_reply(pkt, outbox, reply, FALSE, FALSE);
			xmms_ctrl_packet_free(pkt);
		}
		else
		{
			close(pkt->fd);
			if (pkt->data)
				g_free(pkt->data);
			g_free(pkt);
		}
		return;
	}
	ctrl_dispatch_handle(fd, hdr, data, outbox, going, &ctrl_dispatch_ops);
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
		gint wait_ms = 50;
		gint stream_wait_ms;

		ctrlsocket_backend_reap();
		stream_wait_ms = ctrlsocket_vis_stream_wait_ms();
		if (stream_wait_ms >= 0 && stream_wait_ms < wait_ms)
			wait_ms = stream_wait_ms;
		result = xmms_ctrl_reactor_poll(ctrl_reactor, ctrl_fd, wait_ms, ctrlsocket_serve_request, xmms_ctrl_reactor_outbox(ctrl_reactor));
		ctrlsocket_vis_stream_tick();
		if (result < 0 && errno != EINTR)
			g_warning("ctrlsocket_func(): Control socket poll failed: %s",
				  strerror(errno));
	}
	xmms_ctrl_reactor_flush(ctrl_reactor, XMMS_CTRL_FLUSH_TIMEOUT_MS);
	pthread_exit(NULL);
}
