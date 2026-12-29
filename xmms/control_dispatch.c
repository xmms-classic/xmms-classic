#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <pthread.h>
#include <unistd.h>

#include "control_dispatch.h"

/*
 * Queue and acknowledgement decisions for the control socket. The
 * reactor thread routes requests through ctrl_dispatch_handle(); the
 * owner thread wakes on the bound main context and runs bounded
 * batches through ctrl_dispatch_drain_step(). CtrlDispatchOps injects
 * the player work so tests run these exact decisions over real sockets.
 * The legacy v1 contract holds: an enqueue acknowledgement for
 * owner-dispatched commands, a completion acknowledgement after
 * playlist work, one extended reply with no trailing ACK, and a status
 * reply that keeps registration open.
 */

static GList *packet_list;
static pthread_mutex_t packet_list_mutex = PTHREAD_MUTEX_INITIALIZER;
static GMainContext *owner_context;
static XmmsCtrlOutbox *owner_outbox;
static const CtrlDispatchOps *owner_ops;
static CtrlDispatchQuitFunc owner_quit;
static gpointer owner_quit_data;
static guint owner_generation;
static gboolean wake_pending;
static gboolean dispatch_quiesced;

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

static void bump_generation_locked(void)
{
	owner_generation++;
	if (!owner_generation)
		owner_generation = 1;
}

static GMainContext *request_wake_locked(guint *generation)
{
	if (!owner_context || wake_pending)
		return NULL;
	wake_pending = TRUE;
	*generation = owner_generation;
	return g_main_context_ref(owner_context);
}

static void free_packet_list(GList *freed)
{
	GList *node, *next;
	for (node = freed; node; node = next)
	{
		PacketNode *pkt = node->data;
		next = g_list_next(node);
		if (pkt->fd >= 0 && !pkt->v2)
			close(pkt->fd);
		xmms_ctrl_packet_free(pkt);
	}
	g_list_free(freed);
}

void ctrl_dispatch_reset(void)
{
	GList *freed;
	pthread_mutex_lock(&packet_list_mutex);
	freed = packet_list;
	packet_list = NULL;
	bump_generation_locked();
	wake_pending = FALSE;
	pthread_mutex_unlock(&packet_list_mutex);
	free_packet_list(freed);
}

void ctrl_dispatch_quiesce(void)
{
	GList *freed;
	pthread_mutex_lock(&packet_list_mutex);
	freed = packet_list;
	packet_list = NULL;
	dispatch_quiesced = TRUE;
	bump_generation_locked();
	wake_pending = FALSE;
	pthread_mutex_unlock(&packet_list_mutex);
	free_packet_list(freed);
}

gboolean ctrl_dispatch_quiesced(void)
{
	gboolean quiesced;
	pthread_mutex_lock(&packet_list_mutex);
	quiesced = dispatch_quiesced;
	pthread_mutex_unlock(&packet_list_mutex);
	return quiesced;
}

void ctrl_dispatch_bind_owner(GMainContext *context, XmmsCtrlOutbox *outbox,
			      const CtrlDispatchOps *ops,
			      CtrlDispatchQuitFunc quit, gpointer quit_data)
{
	GMainContext *old;
	pthread_mutex_lock(&packet_list_mutex);
	old = owner_context;
	owner_context = context ? g_main_context_ref(context) : NULL;
	owner_outbox = outbox;
	owner_ops = ops;
	owner_quit = quit;
	owner_quit_data = quit_data;
	dispatch_quiesced = FALSE;
	bump_generation_locked();
	wake_pending = FALSE;
	pthread_mutex_unlock(&packet_list_mutex);
	if (old)
		g_main_context_unref(old);
}

void ctrl_dispatch_unbind_owner(void)
{
	ctrl_dispatch_bind_owner(NULL, NULL, NULL, NULL, NULL);
}
static gboolean v2_status_command(guint32 command)
{
	switch (command)
	{
	case CMD_PLUGIN_SET_ENABLED:
	case CMD_PLUGIN_SET_ENABLED_IDENTITY:
	case CMD_PLUGIN_CONFIGURE:
	case CMD_PLUGIN_CONFIGURE_IDENTITY:
	case CMD_PLUGIN_ABOUT:
	case CMD_PLUGIN_ABOUT_IDENTITY:
	case CMD_OUTPUT_SELECT:
	case CMD_OUTPUT_SELECT_IDENTITY:
	case CMD_CONFIG_SET:
	case CMD_CLIENT_REGISTER:
	case CMD_CLIENT_UNREGISTER:
	case CMD_CLIENT_SHOW:
		return TRUE;
	default:
		return FALSE;
	}
}

static gboolean v2_status_rejected(guint32 command, GByteArray *reply)
{
	XmmsCtrlStatus status;
	if (!v2_status_command(command))
		return FALSE;
	if (!reply || reply->len < sizeof (status))
		return TRUE;
	memcpy(&status, reply->data, sizeof (status));
	return status.ok == 0;
}

static gboolean run_packet_node(PacketNode *pkt, XmmsCtrlOutbox *outbox,
				const CtrlDispatchOps *ops)
{
	gboolean quit_requested = FALSE;
	if (pkt->v2 && pkt->v2_command == CMD_SYNC)
	{
		GByteArray *reply = g_byte_array_new();
		xmms_ctrl_packet_finish_reply(pkt, outbox, reply, FALSE, TRUE);
		xmms_ctrl_packet_free(pkt);
		return FALSE;
	}
	if (xmms_ctrl_server_handles(pkt->hdr.command))
	{
		GByteArray *reply = NULL;
		XmmsCtrlServeResult result;
		gboolean keep_open;
		gint queued_fd = pkt->fd;
		if (pkt->v2)
		{
			result = ops->run_extended(pkt, &reply);
			if (result == XMMS_CTRL_SERVE_ERROR)
				pkt->rejected = TRUE;
			if (!reply)
				reply = g_byte_array_new();
			if (v2_status_rejected(pkt->v2_command, reply))
				pkt->rejected = TRUE;
			xmms_ctrl_packet_finish_reply(pkt, outbox, reply, FALSE, TRUE);
			if (pkt->hdr.command == CMD_CLIENT_REGISTER && ops->registration_replied)
				ops->registration_replied(queued_fd);
			xmms_ctrl_packet_free(pkt);
			return FALSE;
		}
		pkt->fd = -1;
		result = ops->run_extended(pkt, &reply);
		keep_open = result == XMMS_CTRL_SERVE_KEEP_OPEN;
		if (reply)
		{
			xmms_ctrl_outbox_queue_reply(outbox, queued_fd, reply->data, reply->len, FALSE, keep_open);
			g_byte_array_free(reply, TRUE);
			if (pkt->hdr.command == CMD_CLIENT_REGISTER && ops->registration_replied)
				ops->registration_replied(queued_fd);
		}
		else if (!keep_open)
			close(queued_fd);
	}
	else
	{
		quit_requested = ops->run_packet(pkt);
		if (pkt->v2)
		{
			GByteArray *reply = g_byte_array_new();
			xmms_ctrl_packet_finish_reply(pkt, outbox, reply, FALSE, TRUE);
			xmms_ctrl_packet_free(pkt);
			return quit_requested;
		}
		if (pkt->fd >= 0)
		{
			gint queued_fd = pkt->fd;
			pkt->fd = -1;
			xmms_ctrl_outbox_queue_ack(outbox, queued_fd, FALSE);
		}
	}
	xmms_ctrl_packet_free(pkt);
	return quit_requested;
}

gboolean ctrl_dispatch_drain_step(XmmsCtrlOutbox *outbox,
				  const CtrlDispatchOps *ops,
				  gint64 budget_us, gboolean *more)
{
	gint64 started = g_get_monotonic_time();
	gboolean quit_requested = FALSE;
	if (more)
		*more = FALSE;
	for (;;)
	{
		PacketNode *pkt = NULL;
		pthread_mutex_lock(&packet_list_mutex);
		if (packet_list)
		{
			GList *head = packet_list;
			pkt = head->data;
			packet_list = g_list_delete_link(packet_list, head);
		}
		pthread_mutex_unlock(&packet_list_mutex);
		if (!pkt)
			break;
		quit_requested = run_packet_node(pkt, outbox, ops);
		if (quit_requested)
			break;
		if (budget_us >= 0 &&
		    g_get_monotonic_time() - started >= budget_us)
		{
			if (more)
				*more = TRUE;
			break;
		}
	}
	return quit_requested;
}

static gboolean dispatch_owner_wake(gpointer user_data)
{
	guint generation = GPOINTER_TO_UINT(user_data);
	XmmsCtrlOutbox *outbox;
	const CtrlDispatchOps *ops;
	CtrlDispatchQuitFunc quit = NULL;
	gpointer quit_data = NULL;
	gboolean quit_requested = FALSE;
	gboolean keep = FALSE;
	pthread_mutex_lock(&packet_list_mutex);
	if (generation != owner_generation || !owner_outbox || !owner_ops)
	{
		pthread_mutex_unlock(&packet_list_mutex);
		return FALSE;
	}
	outbox = owner_outbox;
	ops = owner_ops;
	pthread_mutex_unlock(&packet_list_mutex);
	quit_requested = ctrl_dispatch_drain_step(outbox, ops, XMMS_CTRL_DISPATCH_BUDGET_US, NULL);
	pthread_mutex_lock(&packet_list_mutex);
	if (generation == owner_generation)
	{
		if (!quit_requested && packet_list)
			keep = TRUE;
		else
			wake_pending = FALSE;
		if (quit_requested)
		{
			quit = owner_quit;
			quit_data = owner_quit_data;
		}
	}
	pthread_mutex_unlock(&packet_list_mutex);
	if (quit)
		quit(quit_data);
	return keep;
}

static void schedule_owner_wake(GMainContext *context, guint generation)
{
	GSource *source;
	if (!context)
		return;
	source = g_idle_source_new();
	g_source_set_priority(source, G_PRIORITY_DEFAULT_IDLE);
	g_source_set_callback(source, dispatch_owner_wake,
			      GUINT_TO_POINTER(generation), NULL);
	g_source_attach(source, context);
	g_source_unref(source);
	g_main_context_unref(context);
}

void ctrl_dispatch_handle(gint fd, const ClientPktHeader *hdr, gpointer data,
			  XmmsCtrlOutbox *outbox, gboolean running,
			  const CtrlDispatchOps *ops)
{
	PacketNode *pkt;
	GMainContext *wake = NULL;
	guint wake_generation = 0;
	if (!xmms_ctrl_v1_request_command(hdr->command) || ctrl_dispatch_quiesced())
	{
		if (fd >= 0)
			close(fd);
		g_free(data);
		return;
	}
	pkt = g_malloc0(sizeof (*pkt));
	pkt->hdr = *hdr;
	pkt->data = data;
	pkt->fd = fd;
	if (xmms_ctrl_server_handles(hdr->command))
	{
		if (xmms_ctrl_registration_command(pkt->hdr.command))
		{
			GByteArray *reply = NULL;
			XmmsCtrlServeResult result;
			gboolean keep_open;
			result = ops->serve_extended(pkt, &reply);
			keep_open = result == XMMS_CTRL_SERVE_KEEP_OPEN;
			if (reply)
			{
				gint queued_fd = pkt->fd;
				xmms_ctrl_packet_finish_reply(pkt, outbox, reply,
							      FALSE, keep_open);
				if (pkt->hdr.command == CMD_CLIENT_REGISTER &&
				    ops->registration_replied)
					ops->registration_replied(queued_fd);
				xmms_ctrl_packet_free(pkt);
			}
			else
			{
				if (!keep_open)
					close(pkt->fd);
				xmms_ctrl_packet_free(pkt);
			}
			return;
		}
		pthread_mutex_lock(&packet_list_mutex);
		if (!running || dispatch_quiesced)
		{
			pthread_mutex_unlock(&packet_list_mutex);
			close(pkt->fd);
			xmms_ctrl_packet_free(pkt);
			return;
		}
		packet_list = g_list_append(packet_list, pkt);
		wake = request_wake_locked(&wake_generation);
		pthread_mutex_unlock(&packet_list_mutex);
		schedule_owner_wake(wake, wake_generation);
		return;
	}
	if (ops->reply_inline(pkt, outbox))
	{
		xmms_ctrl_packet_free(pkt);
		return;
	}
	if (playlist_command(pkt->hdr.command))
	{
		gboolean ack_here = FALSE;
		pthread_mutex_lock(&packet_list_mutex);
		if (dispatch_quiesced)
		{
			pthread_mutex_unlock(&packet_list_mutex);
			close(pkt->fd);
			xmms_ctrl_packet_free(pkt);
			return;
		}
		if (!running)
			ack_here = TRUE;
		else
		{
			packet_list = g_list_append(packet_list, pkt);
			wake = request_wake_locked(&wake_generation);
		}
		pthread_mutex_unlock(&packet_list_mutex);
		if (ack_here)
		{
			xmms_ctrl_outbox_queue_ack(outbox, pkt->fd, FALSE);
			pkt->fd = -1;
			xmms_ctrl_packet_free(pkt);
		}
		schedule_owner_wake(wake, wake_generation);
		return;
	}
	{
		gint queued_fd = pkt->fd;
		pthread_mutex_lock(&packet_list_mutex);
		if (dispatch_quiesced)
		{
			pthread_mutex_unlock(&packet_list_mutex);
			close(queued_fd);
			xmms_ctrl_packet_free(pkt);
			return;
		}
		pkt->fd = -1;
		xmms_ctrl_outbox_queue_ack(outbox, queued_fd, FALSE);
		packet_list = g_list_append(packet_list, pkt);
		wake = request_wake_locked(&wake_generation);
		pthread_mutex_unlock(&packet_list_mutex);
		schedule_owner_wake(wake, wake_generation);
	}
}

void ctrl_dispatch_handle_v2(gint fd, const XmmsCtrlV2FrameHeader *hdr,
			     gpointer data, XmmsCtrlOutbox *outbox,
			     gboolean running, const CtrlDispatchOps *ops)
{
	PacketNode *pkt;
	GMainContext *wake = NULL;
	guint wake_generation = 0;
	if (!hdr || !outbox || !ops)
	{
		g_free(data);
		return;
	}
	if (ctrl_dispatch_quiesced())
	{
		g_free(data);
		if (fd >= 0)
			close(fd);
		return;
	}
	pkt = g_malloc0(sizeof (*pkt));
	pkt->hdr.version = XMMS_CTRL_PROTOCOL_VERSION_V2;
	pkt->hdr.command = hdr->command <= G_MAXUINT16 ?
		(guint16) hdr->command : G_MAXUINT16;
	pkt->hdr.data_length = hdr->length;
	pkt->data = data;
	pkt->fd = fd;
	pkt->v2 = TRUE;
	pkt->request_id = hdr->request_id;
	pkt->v2_command = hdr->command;
	if (!xmms_ctrl_v2_request_command(hdr->command))
	{
		pkt->rejected = TRUE;
		xmms_ctrl_packet_finish_ack(pkt, outbox);
		xmms_ctrl_packet_free(pkt);
		return;
	}
	if (ops->reply_inline(pkt, outbox))
	{
		xmms_ctrl_packet_free(pkt);
		return;
	}
	pthread_mutex_lock(&packet_list_mutex);
	if (!running || dispatch_quiesced)
	{
		pthread_mutex_unlock(&packet_list_mutex);
		pkt->rejected = TRUE;
		xmms_ctrl_packet_finish_ack(pkt, outbox);
		xmms_ctrl_packet_free(pkt);
		return;
	}
	packet_list = g_list_append(packet_list, pkt);
	wake = request_wake_locked(&wake_generation);
	pthread_mutex_unlock(&packet_list_mutex);
	schedule_owner_wake(wake, wake_generation);
}

gboolean ctrl_dispatch_drain(XmmsCtrlOutbox *outbox, const CtrlDispatchOps *ops)
{
	gboolean more;
	gboolean quit_requested;
	do
	{
		quit_requested = ctrl_dispatch_drain_step(outbox, ops,
							  XMMS_CTRL_DISPATCH_BUDGET_US,
							  &more);
	} while (!quit_requested && more);
	return quit_requested;
}
