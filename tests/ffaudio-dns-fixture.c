#include "ffaudio-dns-fixture.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

struct FfDnsServer
{
	gint fd;
	guint16 port;
	gboolean stall;
	gboolean empty_a;
	guint8 answer[16];
	gsize answer_len;
	gint stop;
	gint queries;
	GThread *thread;
};

static gint skip_question(const guint8 *packet, gsize length)
{
	gsize pos = 12;

	while (pos < length && packet[pos] != 0)
	{
		if ((packet[pos] & 0xc0) == 0xc0)
		{
			pos += 2;
			break;
		}
		gsize label = packet[pos];

		if (label == 0 || pos + 1 + label > length)
			return -1;
		pos += 1 + label;
	}
	if (pos >= length || packet[pos] != 0)
		return -1;
	pos++;
	if (pos + 4 > length)
		return -1;
	return (gint) (pos + 4);
}

static void send_empty_answer(FfDnsServer *server, const guint8 *query,
			      gsize question_end, struct sockaddr *from,
			      socklen_t from_len)
{
	guint8 response[512];
	gsize pos = question_end;

	memset(response, 0, sizeof response);
	memcpy(response, query, 2);
	response[2] = 0x81;
	response[3] = 0x80;
	response[4] = 0;
	response[5] = 1;
	response[6] = 0;
	response[7] = 0;
	memcpy(response + 12, query + 12, question_end - 12);
	sendto(server->fd, response, pos, 0, from, from_len);
}

static void reply_query(FfDnsServer *server, const guint8 *query, gsize length,
			struct sockaddr *from, socklen_t from_len)
{
	gint skip = skip_question(query, length);

	if (skip < 0 || server->answer_len == 0)
		return;
	gsize question_end = (gsize) skip;
	guint16 qtype = (guint16) ((query[question_end - 4] << 8) |
				   query[question_end - 3]);

	if (server->empty_a && qtype == 1)
	{
		send_empty_answer(server, query, question_end, from, from_len);
		return;
	}
	if ((qtype == 1 && server->answer_len != 4) ||
	    (qtype == 28 && server->answer_len != 16))
		return;
	guint8 response[512];
	gsize pos = 0;

	memset(response, 0, sizeof response);
	memcpy(response, query, 2);
	response[2] = 0x81;
	response[3] = 0x80;
	response[4] = 0;
	response[5] = 1;
	response[6] = 0;
	response[7] = 1;
	memcpy(response + 12, query + 12, question_end - 12);
	pos = question_end;
	response[pos++] = 0xc0;
	response[pos++] = 0x0c;
	response[pos++] = qtype >> 8;
	response[pos++] = qtype & 0xff;
	response[pos++] = 0;
	response[pos++] = 1;
	response[pos++] = 0;
	response[pos++] = 0;
	response[pos++] = 0;
	response[pos++] = 60;
	response[pos++] = 0;
	response[pos++] = (guint8) server->answer_len;
	memcpy(response + pos, server->answer, server->answer_len);
	pos += server->answer_len;
	sendto(server->fd, response, pos, 0, from, from_len);
}

static gpointer dns_thread(gpointer data)
{
	FfDnsServer *server = data;

	while (!g_atomic_int_get(&server->stop))
	{
		struct pollfd pfd = { .fd = server->fd, .events = POLLIN };
		int ready = poll(&pfd, 1, 20);

		if (ready <= 0)
			continue;
		guint8 query[512];
		struct sockaddr_storage from;
		socklen_t from_len = sizeof from;
		ssize_t got = recvfrom(server->fd, query, sizeof query, 0,
				       (struct sockaddr *) &from, &from_len);

		if (got < 12)
			continue;
		g_atomic_int_inc(&server->queries);
		if (!server->stall)
			reply_query(server, query, (gsize) got,
				    (struct sockaddr *) &from, from_len);
	}
	return NULL;
}

static FfDnsServer *dns_server_start(gboolean stall, gboolean empty_a,
				     const char *answer_ip, GError **error)
{
	FfDnsServer *server = g_new0(FfDnsServer, 1);

	server->stall = stall;
	server->empty_a = empty_a;
	if (answer_ip)
	{
		gboolean v4 = inet_pton(AF_INET, answer_ip, server->answer) == 1;
		gboolean v6 = !v4 && inet_pton(AF_INET6, answer_ip,
					       server->answer) == 1;

		if ((empty_a && v6) || (!empty_a && (v4 || v6)))
			server->answer_len = v6 ? 16 : 4;
		else
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "empty-A DNS mode needs an IPv6 answer "
				    "address, otherwise IPv4 or IPv6");
			g_free(server);
			return NULL;
		}
	}
	server->fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK,
			    0);
	if (server->fd < 0)
	{
		g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(errno),
			    "DNS socket failed");
		g_free(server);
		return NULL;
	}
	struct sockaddr_in addr = {
		.sin_family = AF_INET,
		.sin_addr.s_addr = htonl(INADDR_LOOPBACK),
		.sin_port = 0,
	};
	if (bind(server->fd, (struct sockaddr *) &addr, sizeof addr) < 0)
	{
		g_set_error(error, G_FILE_ERROR, g_file_error_from_errno(errno),
			    "DNS bind failed");
		close(server->fd);
		g_free(server);
		return NULL;
	}
	socklen_t len = sizeof addr;

	getsockname(server->fd, (struct sockaddr *) &addr, &len);
	server->port = ntohs(addr.sin_port);
	server->thread = g_thread_new("ff-dns-fixture", dns_thread, server);
	return server;
}

FfDnsServer *ff_dns_server_start(gboolean stall, const char *answer_ip,
				 GError **error)
{
	return dns_server_start(stall, FALSE, answer_ip, error);
}

/* Definitive NOERROR with no A records; AAAA queries are answered with
 * the given IPv6 address. */
FfDnsServer *ff_dns_server_start_empty_a(const char *aaaa_ip, GError **error)
{
	return dns_server_start(FALSE, TRUE, aaaa_ip, error);
}

void ff_dns_server_stop(FfDnsServer *server)
{
	if (!server)
		return;
	g_atomic_int_set(&server->stop, 1);
	if (server->thread)
		g_thread_join(server->thread);
	close(server->fd);
	g_free(server);
}

guint16 ff_dns_server_port(FfDnsServer *server)
{
	return server->port;
}

guint ff_dns_server_queries(FfDnsServer *server)
{
	return (guint) g_atomic_int_get(&server->queries);
}
