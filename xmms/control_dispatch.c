#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <pthread.h>
#include <unistd.h>

#include "control_dispatch.h"

/*
 * Queue and acknowledgement decisions for the control socket. The
 * reactor thread routes requests through ctrl_dispatch_handle(); the
 * owner thread runs queued packets through ctrl_dispatch_drain().
 * CtrlDispatchOps injects the player work so tests run these exact
 * decisions over real sockets. The legacy v1 contract holds: an enqueue
 * acknowledgement for owner-dispatched commands, a completion
 * acknowledgement after playlist work, one extended reply with no
 * trailing ACK, and a status reply that keeps registration open.
 */

static GList *packet_list;
static pthread_mutex_t packet_list_mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t packet_drained_cond = PTHREAD_COND_INITIALIZER;
static gboolean main_thread_dispatching;

static gboolean playlist_command(guint16 command)
{
	switch (command)
	{
		case CMD_PLAYLIST_ADD:
		case CMD_PLAYLIST_ADD_URL_STRING:
		case CMD_PLAYLIST_INS_URL_STRING:
		case CMD_PLAYLIST_DELETE:
		case CMD_PLAYLIST_CLEAR:
			return TRUE;
		default:
			return FALSE;
	}
}

void ctrl_dispatch_reset(void)
{
	GList *node, *next;

	pthread_mutex_lock(&packet_list_mutex);
	for (node = packet_list; node; node = next)
	{
		PacketNode *pkt = node->data;

		next = g_list_next(node);
		if (pkt->fd >= 0)
			close(pkt->fd);
		xmms_ctrl_packet_free(pkt);
	}
	g_list_free(packet_list);
	packet_list = NULL;
	main_thread_dispatching = FALSE;
	pthread_mutex_unlock(&packet_list_mutex);
}

void ctrl_dispatch_handle(gint fd, const ClientPktHeader *hdr, gpointer data,
			  XmmsCtrlOutbox *outbox, gboolean running,
			  const CtrlDispatchOps *ops)
{
	PacketNode *pkt;

	if (xmms_ctrl_server_handles(hdr->command))
	{
		pkt = g_malloc0(sizeof (*pkt));
		pkt->hdr = *hdr;
		pkt->data = data;
		pkt->fd = fd;
		if (xmms_ctrl_registration_command(pkt->hdr.command))
		{
			GByteArray *reply = NULL;
			XmmsCtrlServeResult result;
			gboolean keep_open;

			result = ops->serve_extended(pkt, &reply);
			keep_open = result == XMMS_CTRL_SERVE_KEEP_OPEN;
			if (reply)
				xmms_ctrl_packet_finish_reply(pkt, outbox, reply,
							      FALSE, keep_open);
			else
			{
				if (!keep_open)
					close(pkt->fd);
				xmms_ctrl_packet_free(pkt);
			}
			return;
		}
		pthread_mutex_lock(&packet_list_mutex);
		if (!running)
		{
			gint queued_fd = pkt->fd;

			pthread_mutex_unlock(&packet_list_mutex);
			close(queued_fd);
			xmms_ctrl_packet_free(pkt);
			return;
		}
		packet_list = g_list_append(packet_list, pkt);
		pthread_mutex_unlock(&packet_list_mutex);
		return;
	}
	if (ops->reply_inline(fd, hdr, data, outbox))
		return;
	pkt = g_malloc0(sizeof (*pkt));
	pkt->hdr = *hdr;
	pkt->data = data;
	pkt->fd = fd;
	if (playlist_command(pkt->hdr.command))
	{
		gint queued_fd = pkt->fd;
		gboolean ack_here = FALSE;

		pthread_mutex_lock(&packet_list_mutex);
		if (!running)
			ack_here = TRUE;
		else if (!main_thread_dispatching)
		{
			ops->run_playlist(pkt);
			ack_here = TRUE;
		}
		else
			packet_list = g_list_append(packet_list, pkt);
		pthread_mutex_unlock(&packet_list_mutex);
		if (ack_here)
		{
			xmms_ctrl_outbox_queue_ack(outbox, queued_fd, FALSE);
			pkt->fd = -1;
			xmms_ctrl_packet_free(pkt);
		}
		return;
	}
	{
		gint queued_fd = pkt->fd;

		pkt->fd = -1;
		pthread_mutex_lock(&packet_list_mutex);
		packet_list = g_list_append(packet_list, pkt);
		pthread_mutex_unlock(&packet_list_mutex);
		xmms_ctrl_outbox_queue_ack(outbox, queued_fd, FALSE);
	}
}

gboolean ctrl_dispatch_drain(XmmsCtrlOutbox *outbox, const CtrlDispatchOps *ops)
{
	GList *node, *next;
	PacketNode *pkt;

	pthread_mutex_lock(&packet_list_mutex);
	main_thread_dispatching = TRUE;
	for (node = packet_list; node; node = next)
	{
		gboolean quit_requested = FALSE;

		pkt = node->data;
		next = g_list_next(node);
		packet_list = g_list_remove_link(packet_list, node);
		g_list_free_1(node);
		if (xmms_ctrl_server_handles(pkt->hdr.command))
		{
			GByteArray *reply = NULL;
			XmmsCtrlServeResult result;
			gboolean keep_open;
			gint queued_fd = pkt->fd;

			pkt->fd = -1;
			result = ops->run_extended(pkt, &reply);
			keep_open = result == XMMS_CTRL_SERVE_KEEP_OPEN;
			if (reply)
			{
				xmms_ctrl_outbox_queue_reply(outbox, queued_fd,
							     reply->data,
							     reply->len,
							     FALSE,
							     keep_open);
				g_byte_array_free(reply, TRUE);
			}
			else if (!keep_open)
				close(queued_fd);
		}
		else
		{
			quit_requested = ops->run_packet(pkt);
			if (pkt->fd >= 0)
			{
				gint queued_fd = pkt->fd;

				pkt->fd = -1;
				xmms_ctrl_outbox_queue_ack(outbox, queued_fd,
							   FALSE);
			}
		}
		xmms_ctrl_packet_free(pkt);
		if (quit_requested)
		{
			pthread_cond_broadcast(&packet_drained_cond);
			pthread_mutex_unlock(&packet_list_mutex);
			return TRUE;
		}
	}
	pthread_cond_broadcast(&packet_drained_cond);
	pthread_mutex_unlock(&packet_list_mutex);
	return FALSE;
}
