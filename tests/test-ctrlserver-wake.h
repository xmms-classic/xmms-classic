#ifndef TEST_CTRLSERVER_WAKE_H
#define TEST_CTRLSERVER_WAKE_H

#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "test-ctrlserver-support.h"
#include "test-ctrlserver-reactor.h"
#include "../xmms/control_dispatch.h"

typedef struct
{
	guint16 command;
	gchar *payload;
}
WakeAction;

typedef struct
{
	XmmsCtrlReactor *reactor;
	XmmsCtrlRegistry *registry;
	XmmsCtrlBackend backend;
	FakeBackend fake;
	struct sockaddr_un address;
	gint listen_fd;
	GMainContext *context;
	GThread *reader_thread;
	GMutex lock;
	GCond cond;
	gboolean stop;
	gboolean block_actions;
	gboolean entered;
	guint16 self_command;
	gboolean self_ok;
	gboolean reject_next;
	gint action_delay_ms;
	guint served;
	guint actions;
	guint quits;
	guint inline_queries;
	guint logged;
	WakeAction log[64];
	GThread *action_thread;
	volatile gint reader_stop;
}
WakeHarness;

static WakeHarness *active;
static gint wake_connect(WakeHarness *harness);

static gboolean wake_reply_inline(PacketNode *pkt, XmmsCtrlOutbox *outbox)
{
	WakeHarness *harness = active;

	if (pkt->hdr.command == CMD_GET_VERSION)
	{
		xmms_ctrl_packet_finish_gint(pkt, outbox, 0x09a3);
		return TRUE;
	}
	if (pkt->hdr.command != CMD_PING)
		return FALSE;
	g_mutex_lock(&harness->lock);
	harness->inline_queries++;
	g_cond_broadcast(&harness->cond);
	g_mutex_unlock(&harness->lock);
	xmms_ctrl_packet_finish_ack(pkt, outbox);
	return TRUE;
}

static XmmsCtrlServeResult wake_serve_extended(PacketNode *pkt,
					       GByteArray **reply)
{
	WakeHarness *harness = active;

	return xmms_ctrl_process_packet(&harness->backend, harness->registry,
					pkt->fd, pkt->hdr.command, pkt->data,
					pkt->hdr.data_length, reply);
}

static gboolean wake_run_packet(PacketNode *pkt)
{
	WakeHarness *harness = active;
	gint delay;
	guint16 self_command;
	gboolean reject;

	g_mutex_lock(&harness->lock);
	reject = harness->reject_next;
	harness->reject_next = FALSE;
	pkt->rejected = reject;
	harness->action_thread = g_thread_self();
	while (harness->block_actions)
	{
		harness->entered = TRUE;
		g_cond_broadcast(&harness->cond);
		g_cond_wait(&harness->cond, &harness->lock);
	}
	harness->entered = FALSE;
	delay = harness->action_delay_ms;
	self_command = harness->self_command;
	harness->self_command = 0;
	g_mutex_unlock(&harness->lock);
	if (delay > 0)
		g_usleep((gulong) delay * 1000);
	if (self_command)
	{
		ServerPktHeader hdr;
		gpointer reply = NULL;
		gint fd = wake_connect(harness);
		gboolean ok;

		send_request(fd, self_command, NULL, 0);
		ok = xmms_ctrl_recv_reply(fd, &hdr, &reply) &&
		     hdr.data_length == 0 && !reply;
		g_free(reply);
		close(fd);
		g_mutex_lock(&harness->lock);
		harness->self_ok = ok;
		g_cond_broadcast(&harness->cond);
		g_mutex_unlock(&harness->lock);
	}
	g_mutex_lock(&harness->lock);
	if (harness->logged < G_N_ELEMENTS(harness->log))
	{
		WakeAction *action = &harness->log[harness->logged++];

		action->command = pkt->hdr.command;
		action->payload = pkt->data ?
			g_strndup(pkt->data, pkt->hdr.data_length) : NULL;
	}
	harness->actions++;
	g_cond_broadcast(&harness->cond);
	g_mutex_unlock(&harness->lock);
	return pkt->hdr.command == CMD_QUIT;
}

static void wake_quit(gpointer data)
{
	WakeHarness *harness = data;

	g_mutex_lock(&harness->lock);
	harness->quits++;
	g_cond_broadcast(&harness->cond);
	g_mutex_unlock(&harness->lock);
}

static const CtrlDispatchOps wake_ops = {
	.reply_inline = wake_reply_inline,
	.serve_extended = wake_serve_extended,
	.run_extended = wake_serve_extended,
	.run_packet = wake_run_packet,
};

static void wake_record_served(WakeHarness *harness)
{
	g_mutex_lock(&harness->lock);
	harness->served++;
	g_cond_broadcast(&harness->cond);
	g_mutex_unlock(&harness->lock);
}

static void wake_handle_request(gint fd, const ClientPktHeader *hdr,
				gpointer data, gpointer user_data)
{
	WakeHarness *harness = user_data;

	ctrl_dispatch_handle(fd, hdr, data,
			     xmms_ctrl_reactor_outbox(harness->reactor), TRUE,
			     &wake_ops);
	wake_record_served(harness);
}

static void wake_handle_v2(gint fd, const XmmsCtrlV2FrameHeader *hdr,
			   gpointer data, gpointer user_data)
{
	WakeHarness *harness = user_data;

	ctrl_dispatch_handle_v2(fd, hdr, data,
				xmms_ctrl_reactor_outbox(harness->reactor),
				TRUE, &wake_ops);
	wake_record_served(harness);
}

static gpointer wake_reader_main(gpointer data)
{
	WakeHarness *harness = data;

	while (!g_atomic_int_get(&harness->reader_stop))
		xmms_ctrl_reactor_poll(harness->reactor, harness->listen_fd,
				       20, wake_handle_request, harness);
	return NULL;
}

static void wake_start(WakeHarness *harness)
{
	memset(harness, 0, sizeof (*harness));
	harness->fake.plugins =
		g_ptr_array_new_with_free_func(xmms_ctrl_plugin_info_free);
	g_mutex_init(&harness->lock);
	g_cond_init(&harness->cond);
	harness->backend = fake_backend(&harness->fake);
	harness->registry = xmms_ctrl_registry_new();
	harness->reactor = xmms_ctrl_reactor_new(5000);
	xmms_ctrl_reactor_set_v2_handler(harness->reactor, wake_handle_v2,
					 harness);
	harness->listen_fd = ctrl_test_listen(&harness->address);
	harness->context = g_main_context_new();
	active = harness;
	ctrl_dispatch_reset();
	ctrl_dispatch_bind_owner(harness->context,
				 xmms_ctrl_reactor_outbox(harness->reactor),
				 &wake_ops, wake_quit, harness);
	harness->reader_thread = g_thread_new("ctrl-wake-reader",
					      wake_reader_main, harness);
}

static void wake_stop(WakeHarness *harness)
{
	guint i;

	g_mutex_lock(&harness->lock);
	harness->stop = TRUE;
	harness->block_actions = FALSE;
	g_cond_broadcast(&harness->cond);
	g_mutex_unlock(&harness->lock);
	g_atomic_int_set(&harness->reader_stop, 1);
	g_thread_join(harness->reader_thread);
	close(harness->listen_fd);
	g_unlink(harness->address.sun_path);
	ctrl_dispatch_unbind_owner();
	ctrl_dispatch_reset();
	while (g_main_context_iteration(harness->context, FALSE))
		;
	g_main_context_unref(harness->context);
	xmms_ctrl_reactor_free(harness->reactor);
	xmms_ctrl_registry_free(harness->registry);
	g_ptr_array_unref(harness->fake.plugins);
	for (i = 0; i < harness->logged; i++)
		g_free(harness->log[i].payload);
	g_cond_clear(&harness->cond);
	g_mutex_clear(&harness->lock);
	active = NULL;
}

typedef enum
{
	WAKE_COUNT_SERVED,
	WAKE_COUNT_ACTIONS,
	WAKE_COUNT_QUITS,
	WAKE_COUNT_INLINE,
	WAKE_COUNT_ENTERED,
}
WakeCounter;

static guint wake_count(WakeHarness *harness, WakeCounter which)
{
	guint value;

	g_mutex_lock(&harness->lock);
	switch (which)
	{
	case WAKE_COUNT_SERVED:
		value = harness->served;
		break;
	case WAKE_COUNT_ACTIONS:
		value = harness->actions;
		break;
	case WAKE_COUNT_QUITS:
		value = harness->quits;
		break;
	case WAKE_COUNT_INLINE:
		value = harness->inline_queries;
		break;
	case WAKE_COUNT_ENTERED:
	default:
		value = harness->entered ? 1 : 0;
		break;
	}
	g_mutex_unlock(&harness->lock);
	return value;
}

static gboolean wake_wait(WakeHarness *harness, WakeCounter which,
			  guint expected, gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;
	gboolean reached = FALSE;

	for (;;)
	{
		if (wake_count(harness, which) >= expected)
		{
			reached = TRUE;
			break;
		}
		if (g_get_monotonic_time() >= deadline)
			break;
		g_mutex_lock(&harness->lock);
		if ((which == WAKE_COUNT_SERVED && harness->served >= expected) ||
		    (which == WAKE_COUNT_ACTIONS && harness->actions >= expected) ||
		    (which == WAKE_COUNT_QUITS && harness->quits >= expected) ||
		    (which == WAKE_COUNT_INLINE &&
		     harness->inline_queries >= expected) ||
		    (which == WAKE_COUNT_ENTERED && harness->entered))
		{
			reached = TRUE;
			g_mutex_unlock(&harness->lock);
			break;
		}
		g_cond_wait_until(&harness->cond, &harness->lock, deadline);
		g_mutex_unlock(&harness->lock);
	}
	return reached;
}

static gboolean wake_pump_until(WakeHarness *harness, guint actions,
				gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;

	while (wake_count(harness, WAKE_COUNT_ACTIONS) < actions &&
	       g_get_monotonic_time() < deadline)
	{
		if (!g_main_context_iteration(harness->context, FALSE))
			g_usleep(1000);
	}
	return wake_count(harness, WAKE_COUNT_ACTIONS) >= actions;
}

static const WakeAction *wake_action_at(WakeHarness *harness, guint index)
{
	return index < harness->logged ? &harness->log[index] : NULL;
}

static void assert_no_bytes(gint fd)
{
	gchar byte;
	gssize got = recv(fd, &byte, 1, MSG_DONTWAIT);

	g_assert_cmpint(got, ==, -1);
	g_assert_cmpint(errno, ==, EAGAIN);
}

static gint wake_connect(WakeHarness *harness)
{
	gint fd = ctrl_test_connect(&harness->address);

	ctrl_test_set_recv_timeout(fd, 2000);
	return fd;
}


#endif
