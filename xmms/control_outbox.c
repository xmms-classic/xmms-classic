#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <errno.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "control_outbox.h"
#include "libxmms/ctrlproto.h"

typedef struct
{
	gint fd;
	GByteArray *buffer;
	gsize inflight;
	gboolean broken;
} OutConn;

struct XmmsCtrlOutbox
{
	GHashTable *conns;
	GMutex lock;
	gsize max_pending;
	gsize max_total;
	gsize pending_bytes;
};

static gpointer fd_key(gint fd)
{
	return GINT_TO_POINTER(fd + 1);
}

XmmsCtrlOutbox *xmms_ctrl_outbox_new(void)
{
	return xmms_ctrl_outbox_new_with_limits(XMMS_CTRL_MAX_PENDING_BYTES,
						XMMS_CTRL_MAX_PENDING_TOTAL);
}

XmmsCtrlOutbox *xmms_ctrl_outbox_new_with_limits(gsize max_pending,
						 gsize max_total)
{
	XmmsCtrlOutbox *outbox = g_new0(XmmsCtrlOutbox, 1);

	outbox->conns = g_hash_table_new(g_direct_hash, g_direct_equal);
	g_mutex_init(&outbox->lock);
	outbox->max_pending = max_pending;
	outbox->max_total = max_total;
	return outbox;
}

static void conn_free(OutConn *conn)
{
	if (!conn)
		return;
	close(conn->fd);
	g_byte_array_free(conn->buffer, TRUE);
	g_free(conn);
}

static OutConn *take_conn_locked(XmmsCtrlOutbox *outbox, gint fd)
{
	OutConn *conn = g_hash_table_lookup(outbox->conns, fd_key(fd));

	if (!conn)
		return NULL;
	g_hash_table_remove(outbox->conns, fd_key(fd));
	outbox->pending_bytes -= conn->buffer->len + conn->inflight;
	return conn;
}

void xmms_ctrl_outbox_free(XmmsCtrlOutbox *outbox)
{
	GHashTableIter iter;
	gpointer value;

	if (!outbox)
		return;
	g_mutex_lock(&outbox->lock);
	g_hash_table_iter_init(&iter, outbox->conns);
	while (g_hash_table_iter_next(&iter, NULL, &value))
	{
		OutConn *conn = value;

		g_hash_table_iter_remove(&iter);
		conn_free(conn);
	}
	outbox->pending_bytes = 0;
	g_mutex_unlock(&outbox->lock);
	g_hash_table_destroy(outbox->conns);
	g_mutex_clear(&outbox->lock);
	g_free(outbox);
}

guint xmms_ctrl_outbox_pending_count(XmmsCtrlOutbox *outbox)
{
	guint count;

	if (!outbox)
		return 0;
	g_mutex_lock(&outbox->lock);
	count = g_hash_table_size(outbox->conns);
	g_mutex_unlock(&outbox->lock);
	return count;
}

gsize xmms_ctrl_outbox_pending_bytes(XmmsCtrlOutbox *outbox)
{
	gsize bytes;

	if (!outbox)
		return 0;
	g_mutex_lock(&outbox->lock);
	bytes = outbox->pending_bytes;
	g_mutex_unlock(&outbox->lock);
	return bytes;
}

static gboolean queue_frame(XmmsCtrlOutbox *outbox, gint fd,
			    GByteArray *frame, gboolean keep_open)
{
	OutConn *conn;
	gint target_fd;
	gsize frame_len = frame->len;

	if (!outbox || fd < 0)
	{
		g_byte_array_free(frame, TRUE);
		if (!keep_open && fd >= 0)
			close(fd);
		return FALSE;
	}

	g_mutex_lock(&outbox->lock);
	conn = g_hash_table_lookup(outbox->conns, fd_key(fd));
	if (conn)
	{
		gsize queued = conn->buffer->len + conn->inflight;

		if (queued + frame_len > outbox->max_pending ||
		    outbox->pending_bytes + frame_len > outbox->max_total)
		{
			if (conn->inflight > 0)
			{
				conn->broken = TRUE;
				outbox->pending_bytes -= conn->buffer->len + conn->inflight;
				g_byte_array_set_size(conn->buffer, 0);
				conn->inflight = 0;
				g_mutex_unlock(&outbox->lock);
				g_byte_array_free(frame, TRUE);
				return FALSE;
			}
			else
			{
				OutConn *dropped = take_conn_locked(outbox, conn->fd);

				g_mutex_unlock(&outbox->lock);
				g_byte_array_free(frame, TRUE);
				conn_free(dropped);
				return FALSE;
			}
		}
	}
	else
	{
		if (frame_len > outbox->max_pending ||
		    outbox->pending_bytes + frame_len > outbox->max_total)
		{
			g_mutex_unlock(&outbox->lock);
			g_byte_array_free(frame, TRUE);
			if (!keep_open)
				close(fd);
			return FALSE;
		}
		target_fd = keep_open ? dup(fd) : fd;
		if (target_fd < 0)
		{
			g_mutex_unlock(&outbox->lock);
			g_byte_array_free(frame, TRUE);
			return FALSE;
		}
		conn = g_new0(OutConn, 1);
		conn->fd = target_fd;
		conn->buffer = g_byte_array_new();
		g_hash_table_insert(outbox->conns, fd_key(target_fd), conn);
	}
	g_byte_array_append(conn->buffer, frame->data, frame->len);
	outbox->pending_bytes += frame_len;
	g_mutex_unlock(&outbox->lock);
	g_byte_array_free(frame, TRUE);
	return TRUE;
}

gboolean xmms_ctrl_outbox_queue_reply(XmmsCtrlOutbox *outbox, gint fd,
				      const void *data, guint32 length,
				      gboolean then_ack, gboolean keep_open)
{
	GByteArray *frame = g_byte_array_new();

	xmms_ctrl_append_reply(frame, data, length);
	if (then_ack)
		xmms_ctrl_append_reply(frame, NULL, 0);
	return queue_frame(outbox, fd, frame, keep_open);
}

gboolean xmms_ctrl_outbox_queue_ack(XmmsCtrlOutbox *outbox, gint fd,
				    gboolean keep_open)
{
	GByteArray *frame = g_byte_array_new();

	xmms_ctrl_append_reply(frame, NULL, 0);
	return queue_frame(outbox, fd, frame, keep_open);
}

guint xmms_ctrl_outbox_prepare_poll(XmmsCtrlOutbox *outbox,
				    struct pollfd *pfds, guint offset,
				    guint max)
{
	GHashTableIter iter;
	gpointer value;
	guint count = 0;

	if (!outbox || !pfds || max == 0)
		return 0;
	g_mutex_lock(&outbox->lock);
	g_hash_table_iter_init(&iter, outbox->conns);
	while (count < max && g_hash_table_iter_next(&iter, NULL, &value))
	{
		OutConn *conn = value;

		pfds[offset + count].fd = conn->fd;
		pfds[offset + count].events = POLLOUT;
		pfds[offset + count].revents = 0;
		count++;
	}
	g_mutex_unlock(&outbox->lock);
	return count;
}

static void drop_fd(XmmsCtrlOutbox *outbox, gint fd)
{
	OutConn *conn;

	g_mutex_lock(&outbox->lock);
	conn = take_conn_locked(outbox, fd);
	g_mutex_unlock(&outbox->lock);
	conn_free(conn);
}

static OutConn *take_broken_locked(XmmsCtrlOutbox *outbox, OutConn *conn)
{
	if (!conn || !conn->broken)
		return NULL;
	g_hash_table_remove(outbox->conns, fd_key(conn->fd));
	return conn;
}

static void flush_fd(XmmsCtrlOutbox *outbox, gint fd)
{
	guint8 chunk[16384];

	for (;;)
	{
		OutConn *conn;
		OutConn *dead = NULL;
		gsize chunk_len;
		ssize_t sent;

		g_mutex_lock(&outbox->lock);
		conn = g_hash_table_lookup(outbox->conns, fd_key(fd));
		dead = take_broken_locked(outbox, conn);
		if (dead)
		{
			g_mutex_unlock(&outbox->lock);
			conn_free(dead);
			return;
		}
		if (!conn || conn->buffer->len == 0)
		{
			g_mutex_unlock(&outbox->lock);
			return;
		}
		chunk_len = MIN(conn->buffer->len, sizeof (chunk));
		memcpy(chunk, conn->buffer->data, chunk_len);
		g_byte_array_remove_range(conn->buffer, 0, chunk_len);
		conn->inflight = chunk_len;
		g_mutex_unlock(&outbox->lock);

		sent = send(fd, chunk, chunk_len, MSG_DONTWAIT | MSG_NOSIGNAL);
		g_mutex_lock(&outbox->lock);
		conn = g_hash_table_lookup(outbox->conns, fd_key(fd));
		dead = take_broken_locked(outbox, conn);
		if (dead)
		{
			g_mutex_unlock(&outbox->lock);
			conn_free(dead);
			return;
		}
		if (!conn)
		{
			g_mutex_unlock(&outbox->lock);
			return;
		}
		if (sent > 0)
		{
			gsize sent_len = (gsize) sent;

			conn->inflight -= sent_len;
			outbox->pending_bytes -= sent_len;
			if (sent_len < chunk_len)
			{
				g_byte_array_prepend(conn->buffer,
						     chunk + sent_len,
						     chunk_len - sent_len);
				conn->inflight = 0;
				g_mutex_unlock(&outbox->lock);
				return;
			}
			if (conn->buffer->len == 0)
			{
				g_hash_table_remove(outbox->conns, fd_key(fd));
				g_mutex_unlock(&outbox->lock);
				conn_free(conn);
				return;
			}
			g_mutex_unlock(&outbox->lock);
			continue;
		}
		if (sent < 0 && errno == EINTR)
		{
			conn->inflight = 0;
			g_byte_array_prepend(conn->buffer, chunk, chunk_len);
			g_mutex_unlock(&outbox->lock);
			continue;
		}
		if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
		{
			conn->inflight = 0;
			g_byte_array_prepend(conn->buffer, chunk, chunk_len);
			g_mutex_unlock(&outbox->lock);
			return;
		}
		conn = take_conn_locked(outbox, fd);
		g_mutex_unlock(&outbox->lock);
		conn_free(conn);
		return;
	}
}

gint xmms_ctrl_outbox_process_poll(XmmsCtrlOutbox *outbox,
				   const struct pollfd *pfds, guint count)
{
	gint events = 0;
	guint i;

	for (i = 0; i < count; i++)
	{
		if (!pfds[i].revents)
			continue;
		events++;
		if (pfds[i].revents & POLLNVAL)
		{
			drop_fd(outbox, pfds[i].fd);
			continue;
		}
		flush_fd(outbox, pfds[i].fd);
	}
	return events;
}
