#include <errno.h>
#include "test-ctrlserver-support.h"
#include "test-ctrlserver-reactor.h"

typedef struct
{
	gint fd;
	guint16 command;
	gpointer data;
	gboolean completion_ack;
} OrderRequest;

typedef struct
{
	XmmsCtrlReactor *reactor;
	XmmsCtrlRegistry *registry;
	XmmsCtrlBackend backend;
	GThread *owner_thread;
	GThread *reader_thread;
	struct sockaddr_un address;
	gint listen_fd;
	GMutex lock;
	GCond cond;
	GQueue queue;
	gboolean stop;
	gboolean blocked;
	gboolean entered;
	gint actions;
	volatile gint reader_stop;
} OrderState;

static gpointer order_owner_main(gpointer data)
{
	OrderState *state = data;

	for (;;)
	{
		OrderRequest *request;

		g_mutex_lock(&state->lock);
		while (g_queue_is_empty(&state->queue) && !state->stop)
			g_cond_wait(&state->cond, &state->lock);
		if (g_queue_is_empty(&state->queue))
		{
			g_mutex_unlock(&state->lock);
			break;
		}
		request = g_queue_pop_head(&state->queue);
		while (state->blocked)
		{
			state->entered = TRUE;
			g_cond_broadcast(&state->cond);
			g_cond_wait(&state->cond, &state->lock);
		}
		state->entered = FALSE;
		state->actions++;
		g_cond_broadcast(&state->cond);
		g_mutex_unlock(&state->lock);
		if (request->completion_ack)
			xmms_ctrl_outbox_queue_ack(xmms_ctrl_reactor_outbox(state->reactor), request->fd, FALSE);
		g_free(request->data);
		g_free(request);
	}
	return NULL;
}

static void order_handle_request(gint fd, const ClientPktHeader *hdr,
				 gpointer data, gpointer user_data)
{
	OrderState *state = user_data;
	XmmsCtrlOutbox *outbox =
		xmms_ctrl_reactor_outbox(state->reactor);
	OrderRequest *request;

	if (hdr->command == CMD_PLAYLIST_ADD ||
	    hdr->command == CMD_PLAYLIST_ADD_URL_STRING)
	{
		request = g_new0(OrderRequest, 1);
		request->fd = fd;
		request->command = hdr->command;
		request->data = data;
		request->completion_ack = TRUE;
		g_mutex_lock(&state->lock);
		g_queue_push_tail(&state->queue, request);
		g_cond_broadcast(&state->cond);
		g_mutex_unlock(&state->lock);
		return;
	}
	if (hdr->command == CMD_PLAY || hdr->command == CMD_PAUSE ||
	    hdr->command == CMD_STOP)
	{
		xmms_ctrl_outbox_queue_ack(outbox, fd, FALSE);
		request = g_new0(OrderRequest, 1);
		request->fd = -1;
		request->command = hdr->command;
		request->data = data;
		g_mutex_lock(&state->lock);
		g_queue_push_tail(&state->queue, request);
		g_cond_broadcast(&state->cond);
		g_mutex_unlock(&state->lock);
		return;
	}
	g_free(data);
	xmms_ctrl_outbox_queue_ack(outbox, fd, FALSE);
}

static gpointer order_reader_main(gpointer data)
{
	OrderState *state = data;

	while (!g_atomic_int_get(&state->reader_stop))
		xmms_ctrl_reactor_poll(state->reactor, state->listen_fd, 20,
				       order_handle_request, state);
	return NULL;
}

static void order_start(OrderState *state)
{
	memset(state, 0, sizeof (*state));
	g_mutex_init(&state->lock);
	g_cond_init(&state->cond);
	g_queue_init(&state->queue);
	state->registry = xmms_ctrl_registry_new();
	state->reactor = xmms_ctrl_reactor_new(5000);
	state->listen_fd = ctrl_test_listen(&state->address);
	state->blocked = TRUE;
	state->owner_thread = g_thread_new("ctrl-order-owner",
					   order_owner_main, state);
	state->reader_thread = g_thread_new("ctrl-order-reader",
					    order_reader_main, state);
}

static void order_release(OrderState *state)
{
	g_mutex_lock(&state->lock);
	state->blocked = FALSE;
	g_cond_broadcast(&state->cond);
	g_mutex_unlock(&state->lock);
}

static gboolean order_wait_entered(OrderState *state, gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;
	gboolean entered;

	g_mutex_lock(&state->lock);
	while (!state->entered)
	{
		if (!g_cond_wait_until(&state->cond, &state->lock, deadline))
			break;
	}
	entered = state->entered;
	g_mutex_unlock(&state->lock);
	return entered;
}

static gboolean order_wait_actions(OrderState *state, gint actions,
				   gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;
	gboolean reached;

	g_mutex_lock(&state->lock);
	while (state->actions < actions)
	{
		if (!g_cond_wait_until(&state->cond, &state->lock, deadline))
			break;
	}
	reached = state->actions >= actions;
	g_mutex_unlock(&state->lock);
	return reached;
}

static gint order_action_count(OrderState *state)
{
	gint actions;

	g_mutex_lock(&state->lock);
	actions = state->actions;
	g_mutex_unlock(&state->lock);
	return actions;
}

static void order_stop(OrderState *state)
{
	OrderRequest *request;

	g_atomic_int_set(&state->reader_stop, 1);
	g_thread_join(state->reader_thread);
	close(state->listen_fd);
	g_unlink(state->address.sun_path);
	g_mutex_lock(&state->lock);
	state->blocked = FALSE;
	state->stop = TRUE;
	g_cond_broadcast(&state->cond);
	g_mutex_unlock(&state->lock);
	g_thread_join(state->owner_thread);
	while ((request = g_queue_pop_head(&state->queue)))
	{
		g_free(request->data);
		g_free(request);
	}
	xmms_ctrl_reactor_free(state->reactor);
	xmms_ctrl_registry_free(state->registry);
	g_cond_clear(&state->cond);
	g_mutex_clear(&state->lock);
}

static void test_enqueue_ack_order(void)
{
	OrderState state;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gint fd;

	order_start(&state);
	fd = ctrl_test_connect(&state.address);
	ctrl_test_set_recv_timeout(fd, 2000);
	send_request(fd, CMD_PLAY, NULL, 0);
	recv_reply(fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(reply);
	g_assert_cmpint(order_action_count(&state), ==, 0);
	order_release(&state);
	g_assert_true(order_wait_actions(&state, 1, 2000));
	g_assert_true(ctrl_test_wait_for_peer_close(fd, 2000));
	close(fd);
	order_stop(&state);
}

static void test_playlist_completion_ack_order(void)
{
	const gchar playlist[] = "track.mp3";
	OrderState state;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	gchar byte;
	gssize got;
	gint fd;

	order_start(&state);
	fd = ctrl_test_connect(&state.address);
	ctrl_test_set_recv_timeout(fd, 2000);
	send_request(fd, CMD_PLAYLIST_ADD_URL_STRING, playlist,
		     sizeof (playlist));
	g_assert_true(order_wait_entered(&state, 2000));
	g_assert_cmpint(order_action_count(&state), ==, 0);
	got = recv(fd, &byte, 1, MSG_DONTWAIT);
	g_assert_cmpint(got, ==, -1);
	g_assert_cmpint(errno, ==, EAGAIN);
	order_release(&state);
	g_assert_true(order_wait_actions(&state, 1, 2000));
	recv_reply(fd, &hdr, &reply);
	g_assert_cmpuint(hdr.data_length, ==, 0);
	g_assert_null(reply);
	g_assert_cmpint(order_action_count(&state), ==, 1);
	g_assert_true(ctrl_test_wait_for_peer_close(fd, 2000));
	close(fd);
	order_stop(&state);
}

void register_ctrlserver_order_tests(void)
{
	g_test_add_func("/ctrlserver/enqueue-ack-order",
			test_enqueue_ack_order);
	g_test_add_func("/ctrlserver/playlist-completion-ack-order",
			test_playlist_completion_ack_order);
}
