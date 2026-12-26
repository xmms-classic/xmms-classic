#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <glib/gstdio.h>

#include "test-ctrlserver-dispatch.h"
#include "test-ctrlserver-reactor.h"

/*
 * Drives the production control dispatch over a real socket. A reader
 * thread runs xmms_ctrl_reactor_poll() with ctrl_dispatch_handle() as
 * its handler, and an owner thread runs ctrl_dispatch_drain() when the
 * test asks for it. The ops hooks record player work instead of
 * performing it, so the queue and acknowledgement decisions under test
 * are the production ones. freeze_after() stops the reader between poll
 * iterations once the given number of requests have been routed, which
 * keeps queued replies unflushed until the test unfreezes it.
 */

static CtrlDispatchHarness *active;

static gboolean dispatch_reply_inline(gint fd, const ClientPktHeader *hdr,
				      gpointer data, XmmsCtrlOutbox *outbox)
{
	/* Player-state replies are not under test; leave every command
	 * to the legacy queue and acknowledgement decisions. */
	(void) fd;
	(void) hdr;
	(void) data;
	(void) outbox;
	return FALSE;
}

static XmmsCtrlServeResult dispatch_extended(PacketNode *pkt,
					     GByteArray **reply)
{
	return xmms_ctrl_process_packet(&active->backend, active->registry,
					pkt->fd, pkt->hdr.command, pkt->data,
					pkt->hdr.data_length, reply);
}

static void dispatch_record_action(PacketNode *pkt)
{
	g_mutex_lock(&active->lock);
	g_free(active->last_payload);
	active->last_command = pkt->hdr.command;
	active->last_payload = pkt->data ?
		g_strndup(pkt->data, pkt->hdr.data_length) : g_strdup("");
	active->action_thread = g_thread_self();
	while (active->block_actions)
	{
		active->entered = TRUE;
		g_cond_broadcast(&active->cond);
		g_cond_wait(&active->cond, &active->lock);
	}
	active->entered = FALSE;
	active->actions++;
	g_cond_broadcast(&active->cond);
	g_mutex_unlock(&active->lock);
}

static gboolean dispatch_run_packet(PacketNode *pkt)
{
	dispatch_record_action(pkt);
	return FALSE;
}

static void dispatch_run_playlist(PacketNode *pkt)
{
	dispatch_record_action(pkt);
}

static const CtrlDispatchOps dispatch_ops = {
	.reply_inline = dispatch_reply_inline,
	.serve_extended = dispatch_extended,
	.run_extended = dispatch_extended,
	.run_packet = dispatch_run_packet,
	.run_playlist = dispatch_run_playlist,
};

static void dispatch_handle_request(gint fd, const ClientPktHeader *hdr,
				    gpointer data, gpointer user_data)
{
	CtrlDispatchHarness *harness = user_data;

	if (harness->slow_sndbuf > 0)
		setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &harness->slow_sndbuf,
			   sizeof (harness->slow_sndbuf));
	ctrl_dispatch_handle(fd, hdr, data,
			     xmms_ctrl_reactor_outbox(harness->reactor), TRUE,
			     &dispatch_ops);
	g_mutex_lock(&harness->lock);
	harness->served++;
	g_cond_broadcast(&harness->cond);
	g_mutex_unlock(&harness->lock);
}

static gpointer dispatch_reader_main(gpointer data)
{
	CtrlDispatchHarness *harness = data;

	while (!g_atomic_int_get(&harness->reader_stop))
	{
		xmms_ctrl_reactor_poll(harness->reactor, harness->listen_fd,
				       20, dispatch_handle_request, harness);
		g_mutex_lock(&harness->lock);
		while (harness->freeze &&
		       harness->served >= harness->freeze_at &&
		       !harness->stop &&
		       !g_atomic_int_get(&harness->reader_stop))
			g_cond_wait(&harness->cond, &harness->lock);
		g_mutex_unlock(&harness->lock);
	}
	return NULL;
}

static gpointer dispatch_owner_main(gpointer data)
{
	CtrlDispatchHarness *harness = data;

	for (;;)
	{
		g_mutex_lock(&harness->lock);
		while (!harness->drain_requested && !harness->stop)
			g_cond_wait(&harness->cond, &harness->lock);
		if (harness->stop)
		{
			g_mutex_unlock(&harness->lock);
			break;
		}
		harness->drain_requested = FALSE;
		g_mutex_unlock(&harness->lock);
		ctrl_dispatch_drain(xmms_ctrl_reactor_outbox(harness->reactor),
				    &dispatch_ops);
		g_mutex_lock(&harness->lock);
		harness->drains++;
		g_cond_broadcast(&harness->cond);
		g_mutex_unlock(&harness->lock);
	}
	return NULL;
}

void ctrl_dispatch_harness_start(CtrlDispatchHarness *harness)
{
	memset(harness, 0, sizeof (*harness));
	g_mutex_init(&harness->lock);
	g_cond_init(&harness->cond);
	harness->backend = fake_backend(&harness->fake);
	harness->registry = xmms_ctrl_registry_new();
	harness->reactor = xmms_ctrl_reactor_new(5000);
	harness->listen_fd = ctrl_test_listen(&harness->address);
	active = harness;
	ctrl_dispatch_reset();
	harness->reader_thread = g_thread_new("ctrl-dispatch-reader",
					      dispatch_reader_main, harness);
	harness->owner_thread = g_thread_new("ctrl-dispatch-owner",
					     dispatch_owner_main, harness);
}

void ctrl_dispatch_harness_stop(CtrlDispatchHarness *harness)
{
	g_mutex_lock(&harness->lock);
	harness->stop = TRUE;
	harness->block_actions = FALSE;
	g_cond_broadcast(&harness->cond);
	g_mutex_unlock(&harness->lock);
	g_atomic_int_set(&harness->reader_stop, 1);
	g_thread_join(harness->reader_thread);
	close(harness->listen_fd);
	g_unlink(harness->address.sun_path);
	g_thread_join(harness->owner_thread);
	ctrl_dispatch_reset();
	xmms_ctrl_reactor_free(harness->reactor);
	xmms_ctrl_registry_free(harness->registry);
	g_free(harness->last_payload);
	g_cond_clear(&harness->cond);
	g_mutex_clear(&harness->lock);
	active = NULL;
}

void ctrl_dispatch_harness_drain(CtrlDispatchHarness *harness)
{
	g_mutex_lock(&harness->lock);
	harness->drain_requested = TRUE;
	g_cond_broadcast(&harness->cond);
	g_mutex_unlock(&harness->lock);
}

void ctrl_dispatch_harness_freeze_after(CtrlDispatchHarness *harness,
					guint served)
{
	g_mutex_lock(&harness->lock);
	harness->freeze = TRUE;
	harness->freeze_at = served;
	g_mutex_unlock(&harness->lock);
}

void ctrl_dispatch_harness_unfreeze(CtrlDispatchHarness *harness)
{
	g_mutex_lock(&harness->lock);
	harness->freeze = FALSE;
	g_cond_broadcast(&harness->cond);
	g_mutex_unlock(&harness->lock);
}

void ctrl_dispatch_harness_block(CtrlDispatchHarness *harness, gboolean block)
{
	g_mutex_lock(&harness->lock);
	harness->block_actions = block;
	if (!block)
		g_cond_broadcast(&harness->cond);
	g_mutex_unlock(&harness->lock);
}

/* One deadline wait for the three harness counters. */
typedef enum
{
	HARNESS_WAIT_DRAINED,
	HARNESS_WAIT_SERVED,
	HARNESS_WAIT_ENTERED,
}
HarnessWait;

static gboolean harness_wait_state(CtrlDispatchHarness *harness,
				   HarnessWait wait, guint expected,
				   gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;
	guint current = 0;
	gboolean reached = FALSE;

	g_mutex_lock(&harness->lock);
	for (;;)
	{
		switch (wait)
		{
		case HARNESS_WAIT_DRAINED:
			current = harness->drains;
			break;
		case HARNESS_WAIT_SERVED:
			current = harness->served;
			break;
		case HARNESS_WAIT_ENTERED:
			current = harness->entered;
			break;
		}
		if (current >= expected)
		{
			reached = TRUE;
			break;
		}
		if (!g_cond_wait_until(&harness->cond, &harness->lock,
				       deadline))
			break;
	}
	g_mutex_unlock(&harness->lock);
	return reached;
}

gboolean ctrl_dispatch_harness_wait_drained(CtrlDispatchHarness *harness,
					    guint drains, gint timeout_ms)
{
	return harness_wait_state(harness, HARNESS_WAIT_DRAINED, drains,
				  timeout_ms);
}

gboolean ctrl_dispatch_harness_wait_served(CtrlDispatchHarness *harness,
					   guint served, gint timeout_ms)
{
	return harness_wait_state(harness, HARNESS_WAIT_SERVED, served,
				  timeout_ms);
}

gboolean ctrl_dispatch_harness_wait_entered(CtrlDispatchHarness *harness,
					    gint timeout_ms)
{
	return harness_wait_state(harness, HARNESS_WAIT_ENTERED, 1,
				  timeout_ms);
}

guint ctrl_dispatch_harness_drains(CtrlDispatchHarness *harness)
{
	guint drains;

	g_mutex_lock(&harness->lock);
	drains = harness->drains;
	g_mutex_unlock(&harness->lock);
	return drains;
}

guint ctrl_dispatch_harness_actions(CtrlDispatchHarness *harness)
{
	guint actions;

	g_mutex_lock(&harness->lock);
	actions = harness->actions;
	g_mutex_unlock(&harness->lock);
	return actions;
}

guint16 ctrl_dispatch_harness_last_command(CtrlDispatchHarness *harness)
{
	guint16 command;

	g_mutex_lock(&harness->lock);
	command = harness->last_command;
	g_mutex_unlock(&harness->lock);
	return command;
}

const gchar *ctrl_dispatch_harness_last_payload(CtrlDispatchHarness *harness)
{
	const gchar *payload;

	g_mutex_lock(&harness->lock);
	payload = harness->last_payload;
	g_mutex_unlock(&harness->lock);
	return payload;
}

gboolean ctrl_dispatch_harness_action_on_reader(CtrlDispatchHarness *harness)
{
	gboolean on_reader;

	g_mutex_lock(&harness->lock);
	on_reader = harness->action_thread == harness->reader_thread;
	g_mutex_unlock(&harness->lock);
	return on_reader;
}
