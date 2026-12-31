#include "ffaudio-http-fixture-internal.h"
#include <errno.h>
#include <netdb.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <gio/gio.h>

static gboolean proxy_auth_ok(FfHttpServer *server, const char *request)
{
	if (!server->options.proxy_auth)
		return TRUE;
	const char *user = server->options.proxy_user ?
		server->options.proxy_user : "";
	const char *pass = server->options.proxy_pass ?
		server->options.proxy_pass : "";
	g_autofree gchar *credentials = g_strdup_printf("%s:%s", user, pass);
	g_autofree gchar *encoded = g_base64_encode(
		(const guchar *) credentials, strlen(credentials));
	g_autofree gchar *expected = g_strdup_printf(
		"Proxy-Authorization: Basic %s", encoded);
	gchar *lower_req = g_ascii_strdown(request, -1);
	gchar *lower_exp = g_ascii_strdown(expected, -1);
	gboolean ok = strstr(lower_req, lower_exp) != NULL;

	g_free(lower_req);
	g_free(lower_exp);
	return ok;
}

static long long parse_range_start(const char *request)
{
	gchar *lower = g_ascii_strdown(request, -1);
	gchar *range = strstr(lower, "range: bytes=");
	long long start = 0;
	if (range)
	{
		range += strlen("range: bytes=");
		if (g_ascii_isdigit(*range))
			start = g_ascii_strtoll(range, NULL, 10);
		else
			start = -1;
	}
	g_free(lower);
	return range ? start : -1;
}

static gboolean write_icy_headers(FfHttpServer *server, ServerConn *conn)
{
	if (server->options.icy_metaint > 0 &&
	    !conn_printf(conn, "icy-metaint: %u\r\n",
			 server->options.icy_metaint))
		return FALSE;
	if (server->options.icy_name &&
	    !conn_printf(conn, "icy-name: %s\r\n",
			 server->options.icy_name))
		return FALSE;
	return conn_write(conn, "Connection: close\r\n");
}

static gboolean send_http_body(FfHttpServer *server, ServerConn *conn,
			       const guint8 *body, gsize len,
			       long long range_start)
{
	gsize offset = 0;
	const char *status = "200 OK";
	if (server->options.icy_status)
	{
		if (!conn_write(conn, "ICY 200 OK\r\n") ||
		    !conn_printf(conn, "Content-Length: %zu\r\n", len) ||
		    !write_icy_headers(server, conn) ||
		    !conn_write(conn, "\r\n"))
			return FALSE;
		return conn_write_all(conn, body, len);
	}
	if (server->options.ignore_range)
		range_start = -1;
	/* Live ICY streams restart at an interval boundary, not a byte range. */
	if (server->options.icy_metaint > 0)
		range_start = 0;
	if (range_start > 0 && (guint64) range_start < len)
	{
		offset = (gsize) range_start;
		status = "206 Partial Content";
	}
	else if (range_start > 0 && (guint64) range_start >= len)
	{
		return conn_write(conn,
			"HTTP/1.1 416 Range Not Satisfiable\r\n"
			"Content-Length: 0\r\nConnection: close\r\n\r\n");
	}
	if (!conn_printf(conn, "HTTP/1.1 %s\r\n", status))
		return FALSE;
	if (offset > 0 &&
	    !conn_printf(conn,
			 "Content-Range: bytes %zu-%zu/%zu\r\n",
			 offset, len - 1, len))
		return FALSE;
	if (!conn_printf(conn, "Content-Length: %zu\r\n", len - offset) ||
	    !write_icy_headers(server, conn) ||
	    !conn_write(conn, "\r\n"))
		return FALSE;
	return conn_write_all(conn, body + offset, len - offset);
}

static gboolean send_chunked(FfHttpServer *server, ServerConn *conn,
			     const guint8 *body, gsize len,
			     gboolean truncated)
{
	if (!conn_write(conn,
		"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n") ||
	    !write_icy_headers(server, conn) ||
	    !conn_write(conn, "\r\n"))
		return FALSE;
	gsize offset = 0;

	while (offset < len)
	{
		gsize chunk = MIN((gsize) 257, len - offset);

		if (!conn_printf(conn, "%zx\r\n", chunk))
			return FALSE;
		if (truncated)
		{
			conn_write_all(conn, body + offset, chunk / 2);
			return TRUE;
		}
		if (!conn_write_all(conn, body + offset, chunk))
			return FALSE;
		if (!conn_write(conn, "\r\n"))
			return FALSE;
		offset += chunk;
	}
	return conn_write(conn, "0\r\n\r\n");
}

static gboolean handle_proxy_tunnel(FfHttpServer *server, ServerConn *conn,
				    const char *request)
{
	if (!proxy_auth_ok(server, request))
		return conn_write(conn,
			"HTTP/1.1 407 Proxy Authentication Required\r\n"
			"Proxy-Authenticate: Basic realm=\"test\"\r\n"
			"Content-Length: 0\r\nConnection: close\r\n\r\n");
	const char *host = server->options.tunnel_host ?:
		"127.0.0.1";
	guint port = server->options.tunnel_port;

	if (!port)
		return FALSE;
	gchar *port_text = g_strdup_printf("%u", port);
	struct addrinfo hints = { .ai_family = AF_UNSPEC,
		.ai_socktype = SOCK_STREAM };
	struct addrinfo *info = NULL;

	if (getaddrinfo(host, port_text, &hints, &info) != 0)
	{
		g_free(port_text);
		return FALSE;
	}
	g_free(port_text);
	gint origin = -1;

	for (struct addrinfo *ai = info; ai; ai = ai->ai_next)
	{
		origin = socket(ai->ai_family, ai->ai_socktype | SOCK_CLOEXEC,
				ai->ai_protocol);
		if (origin < 0)
			continue;
		if (connect(origin, ai->ai_addr, ai->ai_addrlen) == 0)
			break;
		close(origin);
		origin = -1;
	}
	freeaddrinfo(info);
	if (origin < 0)
		return conn_write(conn,
			"HTTP/1.1 502 Bad Gateway\r\nContent-Length: 0\r\n"
			"Connection: close\r\n\r\n");
	if (!conn_write(conn, "HTTP/1.1 200 Connection established\r\n\r\n"))
	{
		close(origin);
		return FALSE;
	}
	guint8 buffer[8192];

	while (!g_atomic_int_get(&server->stop))
	{
		struct pollfd fds[2] = {
			{ .fd = conn->fd, .events = POLLIN },
			{ .fd = origin, .events = POLLIN },
		};
		int ready = poll(fds, 2, 20);

		if (ready < 0)
		{
			if (errno == EINTR)
				continue;
			break;
		}
		if (ready == 0)
			continue;
		if (fds[0].revents & (POLLIN | POLLHUP | POLLERR))
		{
			ssize_t n = recv(conn->fd, buffer, sizeof buffer, 0);

			if (n <= 0)
				break;
			gsize sent = 0;

			while (sent < (gsize) n)
			{
				ssize_t w = send(origin, buffer + sent,
						 (gsize) n - sent, MSG_NOSIGNAL);
				if (w <= 0)
					goto done;
				sent += (gsize) w;
			}
		}
		if (fds[1].revents & (POLLIN | POLLHUP | POLLERR))
		{
			ssize_t n = recv(origin, buffer, sizeof buffer, 0);

			if (n <= 0)
				break;
			gsize sent = 0;

			while (sent < (gsize) n)
			{
				ssize_t w = send(conn->fd, buffer + sent,
						 (gsize) n - sent, MSG_NOSIGNAL);
				if (w <= 0)
					goto done;
				sent += (gsize) w;
			}
		}
	}
done:
	close(origin);
	shutdown(conn->fd, SHUT_RDWR);
	return TRUE;
}

static gchar *request_path(const char *request, gboolean proxy_mode)
{
	const char *line_end = strstr(request, "\r\n");
	const char *space = strchr(request, ' ');

	if (!line_end || !space || space > line_end)
		return g_strdup("/");
	const char *target = space + 1;
	const char *path = target;

	if (proxy_mode && g_ascii_strncasecmp(target, "http://", 7) == 0)
	{
		const char *host = target + 7;
		const char *slash = strchr(host, '/');

		path = slash ? slash : "/";
	}
	const char *version = strchr(path, ' ');
	const char *end = version && version < line_end ? version : line_end;
	const char *query = strchr(path, '?');
	if (query && query < end)
		end = query;
	return g_strndup(path, (gsize) (end - path));
}

void serve_request(FfHttpServer *server, ServerConn *conn,
			  const char *request)
{
	gchar *path = request_path(request, server->options.mode == FF_HTTP_PROXY);
	long long range_start = parse_range_start(request);

	if (server->options.mode == FF_HTTP_PROXY)
	{
		if (g_str_has_prefix(request, "CONNECT "))
			handle_proxy_tunnel(server, conn, request);
		else if (!proxy_auth_ok(server, request))
			conn_write(conn,
				"HTTP/1.1 407 Proxy Authentication Required\r\n"
				"Proxy-Authenticate: Basic realm=\"test\"\r\n"
				"Content-Length: 0\r\nConnection: close\r\n\r\n");
		else
			send_http_body(server, conn, server->options.body,
				       server->options.body_len, range_start);
		g_free(path);
		return;
	}
	if (!strcmp(path, "/stall-headers"))
	{
		wait_for_stop(server, conn);
	}
	else if (!strcmp(path, "/partial-headers"))
	{
		conn_write(conn, "HTTP/1.1 200 OK\r\nContent-Length: 16\r\n");
		wait_for_stop(server, conn);
	}
	else if (!strcmp(path, "/truncated-headers"))
	{
		conn_write(conn, "HTTP/1.1 200 OK\r\nContent-");
	}
	else if (!strcmp(path, "/disconnect"))
	{
		/* Close without a response. */
	}
	else if (!strcmp(path, "/retry"))
	{
		if (g_atomic_int_add(&server->retry_attempts, 1) == 0)
			;
		else
			send_http_body(server, conn, server->options.body,
				       server->options.body_len, range_start);
	}
	else if (!strcmp(path, "/reconnect"))
	{
		if (g_atomic_int_add(&server->retry_attempts, 1) == 0)
		{
			conn_printf(conn,
				"HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n",
				server->options.body_len);
			write_icy_headers(server, conn);
			conn_write(conn, "\r\n");
		}
		else
			send_http_body(server, conn, server->options.body,
				       server->options.body_len, range_start);
	}
	else if (!strcmp(path, "/reconnect-continue"))
	{
		gsize split = MIN(server->options.stall_after,
				  server->options.body_len);

		if (g_atomic_int_add(&server->retry_attempts, 1) == 0)
		{
			conn_printf(conn,
				"HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n",
				server->options.body_len);
			write_icy_headers(server, conn);
			conn_write(conn, "\r\n");
			conn_write_all(conn, server->options.body, split);
		}
		else
		{
			conn_printf(conn,
				"HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n",
				server->options.body_len - split);
			write_icy_headers(server, conn);
			conn_write(conn, "\r\n");
			conn_write_all(conn, server->options.body + split,
				       server->options.body_len - split);
		}
	}
	else if (!strcmp(path, "/reconnect-limit"))
	{
		conn_printf(conn,
			"HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n",
			server->options.body_len + 512);
		write_icy_headers(server, conn);
		conn_write(conn, "\r\n");
		conn_write_all(conn, server->options.body,
			       server->options.body_len);
	}
	else if (!strcmp(path, "/reconnect-timeout"))
	{
		if (g_atomic_int_add(&server->retry_attempts, 1) == 0)
		{
			conn_printf(conn,
				"HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n",
				server->options.body_len);
			write_icy_headers(server, conn);
			conn_write(conn, "\r\n");
			wait_for_stop(server, conn);
		}
		else
			send_http_body(server, conn, server->options.body,
				       server->options.body_len, range_start);
	}
	else if (!strcmp(path, "/reconnect-retry"))
	{
		int attempt = g_atomic_int_add(&server->retry_attempts, 1);

		if (attempt == 0)
		{
			conn_printf(conn,
				"HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n",
				server->options.body_len);
			write_icy_headers(server, conn);
			conn_write(conn, "\r\n");
		}
		else if (attempt == 1)
			conn_write(conn,
				"HTTP/1.1 503 Service Unavailable\r\n"
				"Content-Length: 0\r\nConnection: close\r\n\r\n");
		else
			send_http_body(server, conn, server->options.body,
				       server->options.body_len, range_start);
	}
	else if (!strcmp(path, "/icy-redirect"))
	{
		if (g_atomic_int_add(&server->retry_attempts, 1) == 0)
		{
			conn_printf(conn,
				"HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n",
				server->options.body_len);
			write_icy_headers(server, conn);
			conn_write(conn, "\r\n");
		}
		else
			conn_write(conn,
				"HTTP/1.1 302 Found\r\nLocation: /plain-close\r\n"
				"Content-Length: 0\r\nConnection: close\r\n\r\n");
	}
	else if (!strcmp(path, "/plain-close"))
	{
		conn_write(conn, "HTTP/1.1 200 OK\r\nConnection: close\r\n\r\n");
		conn_write_all(conn, server->options.body,
			       server->options.body_len);
	}
	else if (!strcmp(path, "/not-found"))
		conn_write(conn,
			"HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n"
			"Connection: close\r\n\r\n");
	else if (!strcmp(path, "/icy-invalid"))
		conn_write(conn,
			"HTTP/1.1 200 OK\r\nicy-metaint: 999999999999999999999\r\n"
			"Content-Length: 0\r\nConnection: close\r\n\r\n");
	else if (!strcmp(path, "/redirect-abs"))
		conn_printf(conn,
			"HTTP/1.1 302 Found\r\nLocation: http://127.0.0.1:%u/ok"
			"\r\nContent-Length: 0\r\nConnection: close\r\n\r\n",
			server->port);
	else if (!strcmp(path, "/redirect-rel"))
		conn_write(conn,
			"HTTP/1.1 307 Temporary Redirect\r\nLocation: /ok\r\n"
			"Content-Length: 0\r\nConnection: close\r\n\r\n");
	else if (!strcmp(path, "/redirect-loop"))
		conn_write(conn,
			"HTTP/1.1 302 Found\r\nLocation: /redirect-loop\r\n"
			"Content-Length: 0\r\nConnection: close\r\n\r\n");
	else if (!strcmp(path, "/redirect-scheme"))
		conn_write(conn,
			"HTTP/1.1 302 Found\r\nLocation: file:///etc/passwd\r\n"
			"Content-Length: 0\r\nConnection: close\r\n\r\n");
	else if (!strcmp(path, "/truncated"))
	{
		conn_printf(conn,
			"HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n",
			server->options.body_len + 512);
		write_icy_headers(server, conn);
		conn_write(conn, "\r\n");
		conn_write_all(conn, server->options.body,
			       server->options.body_len);
	}
	else if (!strcmp(path, "/stall-body") ||
		 !strcmp(path, "/stall-prebuffer"))
	{
		gsize stall = MIN(server->options.stall_after,
				  server->options.body_len);
		gsize send_len = server->options.body_len;

		conn_printf(conn,
			"HTTP/1.1 200 OK\r\nContent-Length: %zu\r\n",
			send_len);
		write_icy_headers(server, conn);
		conn_write(conn, "\r\n");
		conn_write_all(conn, server->options.body, stall);
		wait_for_stop(server, conn);
	}
	else if (!strcmp(path, "/chunked"))
		send_chunked(server, conn, server->options.body,
			     server->options.body_len, FALSE);
	else if (!strcmp(path, "/chunked-truncated"))
		send_chunked(server, conn, server->options.body,
			     server->options.body_len, TRUE);
	else if (!strcmp(path, "/close-delimited"))
	{
		conn_write(conn, "HTTP/1.1 200 OK\r\n");
		write_icy_headers(server, conn);
		conn_write(conn, "\r\n");
		conn_write_all(conn, server->options.body,
			       server->options.body_len);
	}
	else if (!strcmp(path, "/delay"))
	{
		delay_ms(server, server->options.delay_ms ?: 200);
		send_http_body(server, conn, server->options.body,
			       server->options.body_len, range_start);
	}
	else if (!strcmp(path, "/ok") || !strcmp(path, "/audio") ||
		 !strcmp(path, "/stall-after"))
		send_http_body(server, conn, server->options.body,
			       server->options.body_len, range_start);
	else
		send_http_body(server, conn, server->options.body,
			       server->options.body_len, range_start);
	g_free(path);
}

