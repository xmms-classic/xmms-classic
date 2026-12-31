#include "net.h"
#include "net_i.h"

#include <errno.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <gio/gio.h>
#include <libavutil/error.h>

#define NET_POLL_MS 20

int ff_wait_fd(int fd, gint16 events, FfCancel *cancel, gint64 deadline)
{
	for (;;)
	{
		if (ff_interrupted(cancel))
			return AVERROR_EXIT;
		gint64 now = g_get_monotonic_time();

		if (now >= deadline)
			return AVERROR(ETIMEDOUT);
		gint64 left_ms = (deadline - now + 999) / 1000;
		int wait_ms = left_ms > NET_POLL_MS ? NET_POLL_MS :
			(int) MAX(left_ms, 1);
		GPollFD pfd = { .fd = fd, .events = events };
		int ready = g_poll(&pfd, 1, wait_ms);

		if (ready < 0)
		{
			if (errno == EINTR)
				continue;
			return AVERROR(errno);
		}
		if (ready > 0)
			return 0;
	}
}

static int connect_one(GInetAddress *address, guint port, FfCancel *cancel,
		       gint64 deadline, int *fd_out)
{
	GSocketAddress *sa = g_inet_socket_address_new(address, port);
	struct sockaddr_storage ss;
	gssize ss_len = g_socket_address_get_native_size(sa);
	gboolean ok = ss_len > 0 && (gsize) ss_len <= sizeof ss &&
		g_socket_address_to_native(sa, &ss, sizeof ss, NULL);

	if (!ok)
	{
		g_object_unref(sa);
		return AVERROR(EINVAL);
	}
	int fd = socket(ss.ss_family, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK,
			0);

	if (fd < 0)
	{
		g_object_unref(sa);
		return AVERROR(errno);
	}
	int flags = 1;
	setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &flags, sizeof flags);
	int ret = connect(fd, (const struct sockaddr *) &ss,
			  (socklen_t) ss_len);

	g_object_unref(sa);
	if (ret < 0 && errno != EINPROGRESS)
	{
		int err = errno;
		close(fd);
		return AVERROR(err);
	}
	if (ret < 0)
	{
		ret = ff_wait_fd(fd, G_IO_OUT, cancel, deadline);
		if (ret < 0)
		{
			close(fd);
			return ret;
		}
		socklen_t err_len = sizeof ret;
		int so_error = 0;

		if (getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_error, &err_len) < 0)
			so_error = errno;
		if (so_error)
		{
			close(fd);
			return AVERROR(so_error);
		}
	}
	*fd_out = fd;
	return 0;
}

int ff_net_start_tls(FfNetConn *conn, const char *host, guint port,
		     const FfHttpOptions *options, FfCancel *cancel,
		     gint64 deadline)
{
	if (!conn || conn->tls)
		return AVERROR(EINVAL);
	if (ff_interrupted(cancel))
		return AVERROR_EXIT;
	return ff_tls_start(conn, host, port, options, cancel, deadline);
}

int ff_net_connect(const char *host, guint port, gboolean tls,
		   const FfHttpOptions *options, FfCancel *cancel,
		   gint64 deadline, FfNetConn **out)
{
	*out = NULL;
	if (ff_interrupted(cancel))
		return AVERROR_EXIT;
	if (!host || !*host || port == 0 || port > 65535)
		return AVERROR(EINVAL);
	GList *addresses = NULL;
	int ret = ff_dns_resolve(host, options, cancel, deadline, &addresses);
	int fd = -1;

	if (ret < 0)
	{
		g_list_free_full(addresses, g_object_unref);
		return ret;
	}
	ret = AVERROR(EHOSTUNREACH);
	for (GList *node = addresses; node; node = node->next)
	{
		if (ff_interrupted(cancel))
		{
			ret = AVERROR_EXIT;
			break;
		}
		ret = connect_one(node->data, port, cancel, deadline, &fd);
		if (ret == 0 || ret == AVERROR_EXIT || ret == AVERROR(ETIMEDOUT))
			break;
	}
	g_list_free_full(addresses, g_object_unref);
	if (ret < 0)
		return ret;
	FfNetConn *conn = g_new0(FfNetConn, 1);

	conn->cancel = cancel;
	conn->fd = fd;
	conn->fd_owned = TRUE;
	if (tls)
	{
		ret = ff_tls_start(conn, host, port, options, cancel, deadline);
		if (ret < 0)
		{
			ff_net_close(conn);
			return ret;
		}
	}
	*out = conn;
	return 0;
}

int ff_net_read(FfNetConn *conn, guint8 *buffer, gsize size, FfCancel *cancel,
		gint64 deadline)
{
	if (!conn || conn->fd < 0 || !buffer || size == 0)
		return AVERROR(EINVAL);
	if (conn->tls)
		return ff_tls_read(conn, buffer, size, cancel, deadline);
	for (;;)
	{
		if (ff_interrupted(cancel))
			return AVERROR_EXIT;
		ssize_t count = recv(conn->fd, buffer, size, 0);

		if (count >= 0)
			return (int) count;
		if (errno == EINTR)
			continue;
		if (errno != EAGAIN && errno != EWOULDBLOCK)
			return AVERROR(errno);
		int ret = ff_wait_fd(conn->fd, G_IO_IN, cancel, deadline);

		if (ret < 0)
			return ret;
	}
}

int ff_net_write(FfNetConn *conn, const guint8 *buffer, gsize size,
		 FfCancel *cancel, gint64 deadline)
{
	if (!conn || conn->fd < 0 || (!buffer && size))
		return AVERROR(EINVAL);
	gsize offset = 0;

	while (offset < size)
	{
		if (ff_interrupted(cancel))
			return AVERROR_EXIT;
		int ret;

		if (conn->tls)
			ret = ff_tls_write(conn, buffer + offset, size - offset,
					cancel, deadline);
		else
		{
			ssize_t count = send(conn->fd, buffer + offset,
					     size - offset, MSG_NOSIGNAL);

			if (count > 0)
				ret = (int) count;
			else if (count < 0 &&
				 (errno == EAGAIN || errno == EWOULDBLOCK))
			{
				ret = ff_wait_fd(conn->fd, G_IO_OUT, cancel,
					      deadline);
				if (ret < 0)
					return ret;
				continue;
			}
			else if (count < 0 && errno == EINTR)
				continue;
			else
				ret = count < 0 ? AVERROR(errno) : AVERROR(EIO);
		}
		if (ret < 0)
			return ret;
		offset += (gsize) ret;
	}
	return 0;
}

void ff_net_close(FfNetConn *conn)
{
	if (!conn)
		return;
	if (conn->fd >= 0)
		shutdown(conn->fd, SHUT_RDWR);
	g_clear_object(&conn->stream);
	g_clear_object(&conn->database);
	g_clear_object(&conn->connection);
	g_clear_object(&conn->socket);
	if (conn->fd_owned && conn->fd >= 0)
		close(conn->fd);
	g_free(conn);
}
