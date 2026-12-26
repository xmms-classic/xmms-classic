#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <errno.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "control_reactor.h"

typedef struct
{
	gint fd;
	XmmsCtrlRequestReader reader;
	gint64 deadline_us;
}
ReactorClient;

struct XmmsCtrlReactor
{
	GPtrArray *clients;
	XmmsCtrlOutbox *outbox;
	gint request_timeout_ms;
};

static XmmsCtrlReactor *reactor_alloc(gint request_timeout_ms)
{
	XmmsCtrlReactor *reactor = g_new0(XmmsCtrlReactor, 1);

	reactor->clients = g_ptr_array_new();
	reactor->request_timeout_ms = request_timeout_ms > 0 ?
		request_timeout_ms : XMMS_CTRL_REQUEST_TIMEOUT_MS;
	return reactor;
}

XmmsCtrlReactor *xmms_ctrl_reactor_new(gint request_timeout_ms)
{
	return xmms_ctrl_reactor_new_with_limits(request_timeout_ms,
						 XMMS_CTRL_MAX_PENDING_BYTES,
						 XMMS_CTRL_MAX_PENDING_TOTAL);
}

XmmsCtrlReactor *xmms_ctrl_reactor_new_with_limits(gint request_timeout_ms,
						   gsize max_pending,
						   gsize max_total)
{
	XmmsCtrlReactor *reactor = reactor_alloc(request_timeout_ms);

	reactor->outbox = xmms_ctrl_outbox_new_with_limits(max_pending, max_total);
	return reactor;
}

XmmsCtrlReactor *xmms_ctrl_reactor_new_with_timeout(gint request_timeout_ms,
						    gint64 flush_timeout_ms)
{
	XmmsCtrlReactor *reactor = reactor_alloc(request_timeout_ms);

	reactor->outbox = xmms_ctrl_outbox_new_with_timeout(XMMS_CTRL_MAX_PENDING_BYTES, XMMS_CTRL_MAX_PENDING_TOTAL, flush_timeout_ms);
	return reactor;
}

XmmsCtrlOutbox *xmms_ctrl_reactor_outbox(XmmsCtrlReactor *reactor)
{
	return reactor ? reactor->outbox : NULL;
}

static void drop_client(XmmsCtrlReactor *reactor, guint index)
{
	ReactorClient *client = g_ptr_array_index(reactor->clients, index);

	close(client->fd);
	xmms_ctrl_request_reader_clear(&client->reader);
	g_free(client);
	g_ptr_array_remove_index(reactor->clients, index);
}

void xmms_ctrl_reactor_free(XmmsCtrlReactor *reactor)
{
	guint i;

	if (!reactor)
		return;
	for (i = 0; i < reactor->clients->len; i++)
	{
		ReactorClient *client = g_ptr_array_index(reactor->clients, i);

		close(client->fd);
		xmms_ctrl_request_reader_clear(&client->reader);
		g_free(client);
	}
	g_ptr_array_free(reactor->clients, TRUE);
	xmms_ctrl_outbox_free(reactor->outbox);
	g_free(reactor);
}

gint xmms_ctrl_reactor_pending(const XmmsCtrlReactor *reactor)
{
	return reactor ? (gint) reactor->clients->len : 0;
}

static gint expire_clients(XmmsCtrlReactor *reactor, gint64 now_us)
{
	gint expired = 0;
	guint i = reactor->clients->len;

	while (i > 0)
	{
		ReactorClient *client;

		i--;
		client = g_ptr_array_index(reactor->clients, i);
		if (client->deadline_us <= now_us)
		{
			drop_client(reactor, i);
			expired++;
		}
	}
	return expired;
}

gint xmms_ctrl_reactor_poll(XmmsCtrlReactor *reactor, gint listen_fd,
			    gint max_wait_ms,
			    XmmsCtrlRequestHandler handler,
			    gpointer user_data)
{
	struct pollfd *pfds;
	ReactorClient *client;
	ClientPktHeader hdr;
	gpointer data = NULL;
	gint events;
	gint wait_ms;
	gint base;
	gint nfds;
	gint ready;
	gint64 now_us;
	guint i;
	guint nclients;
	guint nout;
	guint out_offset;

	if (!reactor)
		return -1;
	now_us = g_get_monotonic_time();
	events = expire_clients(reactor, now_us);
	events += xmms_ctrl_outbox_expire(reactor->outbox);
	nclients = reactor->clients->len;
	nout = xmms_ctrl_outbox_pending_count(reactor->outbox);
	if (nclients == 0 && listen_fd < 0 && nout == 0)
	{
		if (max_wait_ms > 0)
			g_usleep((gulong) max_wait_ms * 1000);
		return events;
	}

	base = listen_fd >= 0 ? 1 : 0;
	nfds = (gint) nclients + base + (gint) nout;
	pfds = g_new0(struct pollfd, nfds);
	if (listen_fd >= 0)
	{
		pfds[0].fd = listen_fd;
		pfds[0].events = POLLIN;
	}
	wait_ms = max_wait_ms;
	now_us = g_get_monotonic_time();
	for (i = 0; i < nclients; i++)
	{
		gint64 left;

		client = g_ptr_array_index(reactor->clients, i);
		pfds[base + i].fd = client->fd;
		pfds[base + i].events = POLLIN;
		left = client->deadline_us - now_us;
		if (left <= 0)
			wait_ms = 0;
		else
		{
			gint remaining_ms = (gint) ((left + 999) / 1000);

			if (wait_ms < 0 || remaining_ms < wait_ms)
				wait_ms = remaining_ms;
		}
	}
	if (nout > 0)
	{
		gint64 deadline = xmms_ctrl_outbox_next_deadline(reactor->outbox);

		if (deadline >= 0)
		{
			gint64 left = deadline - now_us;

			if (left <= 0)
				wait_ms = 0;
			else
			{
				gint remaining_ms = (gint) ((left + 999) / 1000);

				if (wait_ms < 0 || remaining_ms < wait_ms)
					wait_ms = remaining_ms;
			}
		}
	}

	out_offset = (guint) base + nclients;
	if (nout > 0)
		nout = xmms_ctrl_outbox_prepare_poll(reactor->outbox, pfds,
						     out_offset, nout);

	ready = poll(pfds, (nfds_t) (base + nclients + (gint) nout), wait_ms);
	if (ready < 0)
	{
		gint saved_errno = errno;

		g_free(pfds);
		if (saved_errno == EINTR)
			return events;
		return -1;
	}

	if (nout > 0)
		events += xmms_ctrl_outbox_process_poll(reactor->outbox,
							pfds + out_offset,
							nout);

	if (listen_fd >= 0 && (pfds[0].revents & POLLIN))
	{
		gint fd = accept(listen_fd, NULL, NULL);

		if (fd >= 0)
		{
			if (reactor->clients->len >= XMMS_CTRL_MAX_PENDING_CLIENTS)
				close(fd);
			else
			{
				client = g_new0(ReactorClient, 1);

				client->fd = fd;
				xmms_ctrl_request_reader_init(&client->reader);
				client->deadline_us = g_get_monotonic_time() +
					(gint64) reactor->request_timeout_ms *
					1000;
				g_ptr_array_add(reactor->clients, client);
			}
			events++;
		}
	}

	for (i = nclients; i-- > 0;)
	{
		XmmsCtrlReadResult result;

		client = g_ptr_array_index(reactor->clients, i);
		if (pfds[base + i].revents == 0)
			continue;
		data = NULL;
		result = xmms_ctrl_request_reader_read(&client->reader,
						       client->fd, &hdr,
						       &data);
		if (result == XMMS_CTRL_READ_COMPLETE)
		{
			gint fd = client->fd;

			xmms_ctrl_request_reader_clear(&client->reader);
			g_free(client);
			g_ptr_array_remove_index(reactor->clients, i);
			if (handler)
				handler(fd, &hdr, data, user_data);
			else
			{
				close(fd);
				g_free(data);
			}
			events++;
		}
		else if (result == XMMS_CTRL_READ_ERROR ||
			 g_get_monotonic_time() >= client->deadline_us)
		{
			drop_client(reactor, i);
			events++;
		}
	}

	g_free(pfds);
	now_us = g_get_monotonic_time();
	events += expire_clients(reactor, now_us);
	events += xmms_ctrl_outbox_expire(reactor->outbox);
	return events;
}
