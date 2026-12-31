#include "ffaudio-http-fixture-internal.h"

#include <arpa/inet.h>
#include <errno.h>
#include <glib/gstdio.h>
#include <stdarg.h>
#include <netdb.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <gio/gio.h>

static void conn_close(ServerConn *conn)
{
	if (conn->server)
	{
		g_mutex_lock(&conn->server->lock);
		if (conn->server->active_fd == conn->fd)
			conn->server->active_fd = -1;
		g_mutex_unlock(&conn->server->lock);
	}
	if (conn->stream)
		g_clear_object(&conn->stream);
	if (conn->connection)
		g_clear_object(&conn->connection);
	if (conn->socket)
		g_clear_object(&conn->socket);
	if (!conn->tls && conn->fd >= 0)
		close(conn->fd);
	conn->fd = -1;
}

static int conn_read(ServerConn *conn, guint8 *buffer, gsize size)
{
	if (conn->tls)
	{
		GError *error = NULL;
		gssize got = g_input_stream_read(conn->input, buffer, size,
						 NULL, &error);
		int ret = got < 0 ? -1 : (int) got;

		g_clear_error(&error);
		return ret;
	}
	ssize_t got = recv(conn->fd, buffer, size, 0);

	if (got < 0 && (errno == EINTR || errno == EAGAIN))
		return 0;
	return got < 0 ? -1 : (int) got;
}

gboolean conn_write_all(ServerConn *conn, const guint8 *data, gsize size)
{
	gsize offset = 0;

	while (offset < size)
	{
		if (g_atomic_int_get(&conn->server->stop))
			return FALSE;
		if (conn->tls)
		{
			GError *error = NULL;
			gssize wrote = g_output_stream_write(conn->output,
							     data + offset,
							     size - offset,
							     NULL, &error);
			gboolean ok = wrote > 0;

			g_clear_error(&error);
			if (!ok)
				return FALSE;
			offset += (gsize) wrote;
		}
		else
		{
			ssize_t wrote = send(conn->fd, data + offset,
					     size - offset, MSG_NOSIGNAL);

			if (wrote < 0 && (errno == EINTR || errno == EAGAIN))
			{
				g_usleep(1000);
				continue;
			}
			if (wrote <= 0)
				return FALSE;
			offset += (gsize) wrote;
		}
	}
	return TRUE;
}

gboolean conn_write(ServerConn *conn, const char *text)
{
	return conn_write_all(conn, (const guint8 *) text, strlen(text));
}

gboolean conn_printf(ServerConn *conn, const char *format, ...)
{
	va_list args;
	va_start(args, format);
	gchar *text = g_strdup_vprintf(format, args);
	va_end(args);
	gboolean ok = conn_write(conn, text);

	g_free(text);
	return ok;
}

void wait_for_stop(FfHttpServer *server, ServerConn *conn)
{
	while (!g_atomic_int_get(&server->stop))
	{
		if (!conn->tls)
		{
			struct pollfd pfd = { .fd = conn->fd,
				.events = POLLIN | POLLHUP | POLLERR };
			int ready = poll(&pfd, 1, 5);

			if (ready > 0 &&
			    (pfd.revents & (POLLHUP | POLLERR | POLLNVAL)))
				return;
			if (ready > 0 && (pfd.revents & POLLIN))
			{
				char byte;
				ssize_t got = recv(conn->fd, &byte, 1,
						    MSG_PEEK | MSG_DONTWAIT);
				if (got <= 0)
					return;
			}
		}
		else
			g_usleep(5000);
	}
}

void delay_ms(FfHttpServer *server, guint ms)
{
	gint64 deadline = g_get_monotonic_time() + (gint64) ms * 1000;

	while (!g_atomic_int_get(&server->stop) &&
	       g_get_monotonic_time() < deadline)
		g_usleep(5000);
}

static void handle_connection(FfHttpServer *server, gint fd)
{
	ServerConn conn = { .server = server, .fd = fd };

	g_atomic_int_inc(&server->connections);
	g_mutex_lock(&server->lock);
	server->active_fd = fd;
	g_mutex_unlock(&server->lock);
	if (server->options.tls)
	{
		GError *error = NULL;
		conn.socket = g_socket_new_from_fd(fd, &error);

		if (!conn.socket)
		{
			g_clear_error(&error);
			conn_close(&conn);
			return;
		}
		conn.tls = TRUE;
		conn.connection = g_socket_connection_factory_create_connection(
			conn.socket);
		conn.stream = g_tls_server_connection_new(
			G_IO_STREAM(conn.connection), server->certificate,
			&error);
		if (!conn.stream)
		{
			g_clear_error(&error);
			conn_close(&conn);
			return;
		}
		gboolean ok = g_tls_connection_handshake(
			G_TLS_CONNECTION(conn.stream), NULL, &error);

		g_clear_error(&error);
		if (!ok)
		{
			conn_close(&conn);
			return;
		}
		conn.input = g_io_stream_get_input_stream(conn.stream);
		conn.output = g_io_stream_get_output_stream(conn.stream);
	}
	gchar request[16384];
	gsize length = 0;

	while (length + 1 < sizeof request)
	{
		int got = conn_read(&conn, (guint8 *) request + length,
				    sizeof request - 1 - length);

		if (got <= 0)
			break;
		length += (gsize) got;
		request[length] = '\0';
		if (strstr(request, "\r\n\r\n"))
			break;
	}
	if (!strstr(request, "\r\n\r\n"))
	{
		conn_close(&conn);
		return;
	}
	g_mutex_lock(&server->lock);
	g_free(server->last_request);
	server->last_request = g_strdup(request);
	g_mutex_unlock(&server->lock);
	g_atomic_int_inc(&server->requests);
	serve_request(server, &conn, request);
	conn_close(&conn);
}

static gpointer server_thread(gpointer data)
{
	FfHttpServer *server = data;

	while (!g_atomic_int_get(&server->stop))
	{
		struct pollfd pfd = { .fd = server->listen_fd,
			.events = POLLIN };
		int ready = poll(&pfd, 1, 20);

		if (ready < 0)
		{
			if (errno == EINTR)
				continue;
			break;
		}
		if (ready == 0)
			continue;
		struct sockaddr_in peer;
		socklen_t peer_len = sizeof peer;
		gint fd = accept4(server->listen_fd,
				  (struct sockaddr *) &peer, &peer_len,
				  SOCK_CLOEXEC);

		if (fd < 0)
		{
			if (errno == EINTR || errno == EAGAIN ||
			    errno == EWOULDBLOCK)
				continue;
			break;
		}
		handle_connection(server, fd);
	}
	return NULL;
}

FfHttpServer *ff_http_server_start(const FfHttpServerOptions *options,
				   GError **error)
{
	FfHttpServer *server = g_new0(FfHttpServer, 1);

	server->options = *options;
	server->active_fd = -1;
	g_mutex_init(&server->lock);
	server->listen_fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC |
				   SOCK_NONBLOCK, 0);
	if (server->listen_fd < 0)
	{
		g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(errno),
			    "socket failed");
		g_free(server);
		return NULL;
	}
	int one = 1;
	setsockopt(server->listen_fd, SOL_SOCKET, SO_REUSEADDR, &one,
		   sizeof one);
	struct sockaddr_in addr = {
		.sin_family = AF_INET,
		.sin_addr.s_addr = htonl(INADDR_LOOPBACK),
		.sin_port = 0,
	};
	if (bind(server->listen_fd, (struct sockaddr *) &addr,
		 sizeof addr) < 0 ||
	    listen(server->listen_fd, 16) < 0)
	{
		g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(errno),
			    "loopback bind failed");
		close(server->listen_fd);
		g_free(server);
		return NULL;
	}
	socklen_t length = sizeof addr;

	getsockname(server->listen_fd, (struct sockaddr *) &addr, &length);
	server->port = ntohs(addr.sin_port);
	if (options->tls)
	{
		server->cert_path = ff_test_write_tls_file(
			ff_test_server_cert_pem(), error);
		if (server->cert_path)
			server->key_path = ff_test_write_tls_file(
				ff_test_server_key_pem(), error);
		if (server->key_path)
			server->certificate = g_tls_certificate_new_from_files(
				server->cert_path, server->key_path, error);
		if (!server->certificate)
		{
			close(server->listen_fd);
			if (server->cert_path)
				g_unlink(server->cert_path);
			if (server->key_path)
				g_unlink(server->key_path);
			g_free(server->cert_path);
			g_free(server->key_path);
			g_free(server);
			return NULL;
		}
	}
	server->thread = g_thread_new("ff-http-fixture", server_thread,
				      server);
	return server;
}

void ff_http_server_stop(FfHttpServer *server)
{
	if (!server)
		return;
	g_atomic_int_set(&server->stop, 1);
	g_mutex_lock(&server->lock);
	if (server->active_fd >= 0)
		shutdown(server->active_fd, SHUT_RDWR);
	g_mutex_unlock(&server->lock);
	if (server->thread)
		g_thread_join(server->thread);
	close(server->listen_fd);
	if (server->cert_path)
		g_unlink(server->cert_path);
	if (server->key_path)
		g_unlink(server->key_path);
	g_clear_object(&server->certificate);
	g_free(server->last_request);
	g_free(server->cert_path);
	g_free(server->key_path);
	g_mutex_clear(&server->lock);
	g_free(server);
}

guint ff_http_server_port(FfHttpServer *server)
{
	return server->port;
}

guint ff_http_server_requests(FfHttpServer *server)
{
	return (guint) g_atomic_int_get(&server->requests);
}

guint ff_http_server_connections(FfHttpServer *server)
{
	return (guint) g_atomic_int_get(&server->connections);
}

gchar *ff_http_server_last_request(FfHttpServer *server)
{
	g_mutex_lock(&server->lock);
	gchar *copy = g_strdup(server->last_request);
	g_mutex_unlock(&server->lock);
	return copy;
}

void ff_http_server_reset(FfHttpServer *server)
{
	g_atomic_int_set(&server->requests, 0);
	g_atomic_int_set(&server->connections, 0);
	g_atomic_int_set(&server->retry_attempts, 0);
	g_mutex_lock(&server->lock);
	g_clear_pointer(&server->last_request, g_free);
	g_mutex_unlock(&server->lock);
}

gboolean ff_http_server_wait_requests(FfHttpServer *server, guint count,
				      guint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;

	while (ff_http_server_requests(server) < count)
	{
		if (g_get_monotonic_time() >= deadline)
			return FALSE;
		g_usleep(2000);
	}
	return TRUE;
}

gboolean ff_http_server_wait_idle(FfHttpServer *server, guint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;

	for (;;)
	{
		g_mutex_lock(&server->lock);
		gboolean idle = server->active_fd < 0;
		g_mutex_unlock(&server->lock);
		if (idle)
			return TRUE;
		if (g_get_monotonic_time() >= deadline)
			return FALSE;
		g_usleep(2000);
	}
}
