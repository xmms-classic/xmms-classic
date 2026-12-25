#include "net.h"
#include "net_i.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <gio/gio.h>
#include <libavutil/error.h>

#define DNS_HEADER_SIZE 12
#define DNS_MAX_PACKET 2048

static gchar **read_resolv_conf(guint *server_count, gchar ***search_out,
				guint *search_count)
{
	gchar *data = NULL;
	if (!g_file_get_contents("/etc/resolv.conf", &data, NULL, NULL))
		return NULL;
	gchar **lines = g_strsplit(data, "\n", -1);
	gchar **servers = g_new0(gchar *, 9);
	gchar **search = g_new0(gchar *, 16);
	guint count = 0, scount = 0;

	for (guint i = 0; lines[i] && count < 4; i++)
	{
		gchar **parts = g_strsplit_set(lines[i], " \t", -1);
		guint p = 0;

		while (parts[p] && !*parts[p])
			p++;
		if (!parts[p] || parts[p][0] == '#')
		{
			g_strfreev(parts);
			continue;
		}
		if (!strcmp(parts[p], "nameserver") && parts[p + 1] &&
		    count < 8)
		{
			g_free(servers[count]);
			servers[count++] = g_strdup(parts[p + 1]);
		}
		else if ((!strcmp(parts[p], "search") ||
			  !strcmp(parts[p], "domain")))
		{
			for (guint j = p + 1; parts[j] && scount < 15; j++)
				if (*parts[j] && parts[j][0] != '#')
				{
					g_free(search[scount]);
					search[scount++] = g_strdup(parts[j]);
				}
		}
		g_strfreev(parts);
	}
	g_strfreev(lines);
	g_free(data);
	*server_count = count;
	*search_out = search;
	*search_count = scount;
	return servers;
}

static gboolean parse_dns_server(const char *text, struct sockaddr_storage *ss,
				 socklen_t *len)
{
	gchar *host = g_strdup(text);
	guint port = 53;
	gchar *colon = strrchr(host, ':');

	if (colon && host[0] != '[' && strchr(host, ':') == colon)
	{
		*colon = '\0';
		port = (guint) g_ascii_strtoull(colon + 1, NULL, 10);
	}
	else if (host[0] == '[')
	{
		gchar *close = strchr(host, ']');

		if (!close)
		{
			g_free(host);
			return FALSE;
		}
		*close = '\0';
		if (close[1] == ':')
			port = (guint) g_ascii_strtoull(close + 2, NULL, 10);
		memmove(host, host + 1, strlen(host));
	}
	memset(ss, 0, sizeof *ss);
	struct sockaddr_in *in4 = (struct sockaddr_in *) ss;
	struct sockaddr_in6 *in6 = (struct sockaddr_in6 *) ss;

	if (inet_pton(AF_INET, host, &in4->sin_addr) == 1)
	{
		in4->sin_family = AF_INET;
		in4->sin_port = htons((guint16) port);
		*len = sizeof *in4;
		g_free(host);
		return port > 0 && port <= 65535;
	}
	if (inet_pton(AF_INET6, host, &in6->sin6_addr) == 1)
	{
		in6->sin6_family = AF_INET6;
		in6->sin6_port = htons((guint16) port);
		*len = sizeof *in6;
		g_free(host);
		return port > 0 && port <= 65535;
	}
	g_free(host);
	return FALSE;
}

static gboolean read_hosts(const char *host, GList **addresses)
{
	gchar *data = NULL;

	if (!g_file_get_contents("/etc/hosts", &data, NULL, NULL))
		return FALSE;
	gchar **lines = g_strsplit(data, "\n", -1);
	gboolean found = FALSE;

	for (guint i = 0; lines[i]; i++)
	{
		gchar *hash = strchr(lines[i], '#');

		if (hash)
			*hash = '\0';
		gchar **parts = g_strsplit_set(lines[i], " \t", -1);
		guint p = 0;

		while (parts[p] && !*parts[p])
			p++;
		if (!parts[p])
		{
			g_strfreev(parts);
			continue;
		}
		GInetAddress *addr = g_inet_address_new_from_string(parts[p]);

		if (addr)
		{
			for (guint j = p + 1; parts[j]; j++)
			{
				if (*parts[j] && g_ascii_strcasecmp(parts[j], host) == 0)
				{
					*addresses = g_list_append(*addresses, addr);
					addr = NULL;
					found = TRUE;
					break;
				}
			}
			if (addr)
				g_object_unref(addr);
		}
		g_strfreev(parts);
	}
	g_strfreev(lines);
	g_free(data);
	return found;
}

static gchar *encode_dns_name(const char *name)
{
	GString *out = g_string_new(NULL);
	const char *part = name;
	gsize len = strlen(name);

	if (len == 0 || len > 253)
	{
		g_string_free(out, TRUE);
		return NULL;
	}
	while (*part)
	{
		const char *dot = strchr(part, '.');
		gsize label = dot ? (gsize) (dot - part) : strlen(part);

		if (label == 0 || label > 63)
		{
			g_string_free(out, TRUE);
			return NULL;
		}
		g_string_append_c(out, (gchar) label);
		g_string_append_len(out, part, label);
		part += label;
		if (*part == '.')
			part++;
	}
	g_string_append_c(out, '\0');
	return g_string_free(out, FALSE);
}

static guint16 read_u16(const guint8 *p)
{
	return (guint16) ((p[0] << 8) | p[1]);
}

static gboolean parse_dns_response(const guint8 *packet, gsize length,
				   guint16 id, guint16 qtype,
				   GList **addresses, gboolean *truncated,
				   int *rcode)
{
	if (length < DNS_HEADER_SIZE || read_u16(packet) != id)
		return FALSE;
	guint16 flags = read_u16(packet + 2);

	*truncated = (flags & 0x0200) != 0;
	if (!(flags & 0x8000))
		return FALSE;
	*rcode = flags & 0x0f;
	if (*rcode != 0)
		return TRUE;
	guint qdcount = read_u16(packet + 4);
	guint ancount = read_u16(packet + 6);
	gsize pos = DNS_HEADER_SIZE;

	for (guint i = 0; i < qdcount; i++)
	{
		while (pos < length && packet[pos] != 0)
		{
			if ((packet[pos] & 0xc0) == 0xc0)
			{
				pos += 2;
				break;
			}
			gsize label = packet[pos];

			if (label == 0 || pos + 1 + label > length)
				return FALSE;
			pos += 1 + label;
		}
		if (pos >= length)
			return FALSE;
		if (packet[pos] == 0)
			pos++;
		if (pos + 4 > length)
			return FALSE;
		pos += 4;
	}
	for (guint i = 0; i < ancount && pos < length; i++)
	{
		while (pos < length)
		{
			if ((packet[pos] & 0xc0) == 0xc0)
			{
				pos += 2;
				break;
			}
			gsize label = packet[pos++];

			if (label == 0)
				break;
			if (pos + label > length)
				return FALSE;
			pos += label;
		}
		if (pos + 10 > length)
			return FALSE;
		guint16 type = read_u16(packet + pos);
		guint16 klass = read_u16(packet + pos + 2);
		guint16 rdlength = read_u16(packet + pos + 8);

		pos += 10;
		if (pos + rdlength > length)
			return FALSE;
		if (klass == 1 && type == qtype &&
		    ((type == 1 && rdlength == 4) ||
		     (type == 28 && rdlength == 16)))
		{
			GInetAddress *addr = g_inet_address_new_from_bytes(
				packet + pos, type == 1 ? G_SOCKET_FAMILY_IPV4 :
				G_SOCKET_FAMILY_IPV6);
			*addresses = g_list_append(*addresses, addr);
		}
		pos += rdlength;
	}
	return TRUE;
}

static int query_udp(const struct sockaddr_storage *server, socklen_t server_len,
		     const guint8 *query, gsize query_len, guint16 id,
		     guint16 qtype, FfCancel *cancel, gint64 deadline,
		     GList **addresses, gboolean *truncated)
{
	int fd = socket(server->ss_family, SOCK_DGRAM | SOCK_CLOEXEC | SOCK_NONBLOCK,
			0);

	if (fd < 0)
		return AVERROR(errno);
	ssize_t sent = sendto(fd, query, query_len, 0,
			      (const struct sockaddr *) server, server_len);

	if (sent != (ssize_t) query_len)
	{
		int ret = sent < 0 ? AVERROR(errno) : AVERROR(EIO);
		close(fd);
		return ret;
	}
	guint8 packet[DNS_MAX_PACKET];
	int ret = 0;
	gboolean got_response = FALSE;

	while (!got_response)
	{
		int wait = ff_wait_fd(fd, G_IO_IN, cancel, deadline);

		if (wait < 0)
		{
			ret = wait;
			break;
		}
		ssize_t got = recvfrom(fd, packet, sizeof packet, 0, NULL, NULL);

		if (got < 0)
		{
			if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
				continue;
			ret = AVERROR(errno);
			break;
		}
		gboolean tr = FALSE;
		int rcode = 0;
		GList *found = NULL;

		gboolean parsed = parse_dns_response(packet, (gsize) got, id,
						     qtype, &found, &tr,
						     &rcode);
		if (!parsed)
		{
			g_list_free_full(found, g_object_unref);
			continue;
		}
		if (tr)
		{
			g_list_free_full(found, g_object_unref);
			*truncated = TRUE;
			ret = AVERROR(EMSGSIZE);
			break;
		}
		if (rcode != 0)
		{
			g_list_free_full(found, g_object_unref);
			ret = AVERROR(EHOSTUNREACH);
			break;
		}
		/* A NOERROR reply is definitive even without records of the
		 * queried type; return success with no addresses so the
		 * caller falls back to the other address family. */
		*addresses = g_list_concat(*addresses, found);
		got_response = TRUE;
	}
	close(fd);
	return ret;
}

static int resolve_name_one(const gchar *name, guint16 qtype,
			    gchar *const *servers, guint server_count,
			    FfCancel *cancel, gint64 deadline, GList **addresses)
{
	gchar *encoded = encode_dns_name(name);

	if (!encoded)
		return AVERROR(EINVAL);
	gsize qname_len = strlen(encoded) + 1;
	gsize query_len = DNS_HEADER_SIZE + qname_len + 4;
	guint8 *query = g_malloc0(query_len);
	guint16 id = (guint16) (g_random_int() | 1);
	query[0] = id >> 8;
	query[1] = id & 0xff;
	query[2] = 0x01; /* recursion desired */
	query[3] = 0x00;
	query[5] = 1;
	memcpy(query + DNS_HEADER_SIZE, encoded, qname_len);
	guint8 *tail = query + DNS_HEADER_SIZE + qname_len;

	tail[0] = qtype >> 8;
	tail[1] = qtype & 0xff;
	tail[3] = 1;
	g_free(encoded);
	int ret = AVERROR(EHOSTUNREACH);
	gboolean truncated = FALSE;
	gboolean answered = FALSE;

	for (guint i = 0; i < server_count && !*addresses; i++)
	{
		struct sockaddr_storage ss;
		socklen_t ss_len = 0;

		if (!parse_dns_server(servers[i], &ss, &ss_len))
			continue;
		ret = query_udp(&ss, ss_len, query, query_len, id, qtype,
				cancel, deadline, addresses, &truncated);
		if (ret == 0)
			answered = TRUE;
		if (ret == AVERROR_EXIT || ret == AVERROR(ETIMEDOUT))
			break;
		if (*addresses)
			ret = 0;
		else if (truncated)
			ret = AVERROR(EMSGSIZE);
	}
	/* A definitive empty reply stays a successful resolution so the
	 * caller can try the other address family; later servers cannot
	 * undo it. */
	if (answered && !*addresses)
		ret = 0;
	g_free(query);
	return ret;
}

int ff_dns_resolve(const char *host, const FfHttpOptions *options,
		   FfCancel *cancel, gint64 deadline, GList **addresses)
{
	gchar *clean = g_strdup(host);
	gsize len = strlen(clean);

	if (len >= 2 && clean[0] == '[' && clean[len - 1] == ']')
	{
		memmove(clean, clean + 1, len - 2);
		clean[len - 2] = '\0';
	}
	GInetAddress *literal = g_inet_address_new_from_string(clean);

	if (literal)
	{
		*addresses = g_list_append(*addresses, literal);
		g_free(clean);
		return 0;
	}
	if (read_hosts(clean, addresses))
	{
		g_free(clean);
		return 0;
	}
	guint server_count = 0, search_count = 0;
	gchar **search = NULL;
	gchar **servers = NULL;
	gchar *configured[2] = { NULL, NULL };
	guint count = 0;

	if (options->dns_server && *options->dns_server)
	{
		configured[0] = (gchar *) options->dns_server;
		servers = configured;
		count = 1;
	}
	else
	{
		servers = read_resolv_conf(&server_count, &search, &search_count);
		count = server_count;
	}
	int ret = AVERROR(EHOSTUNREACH);

	if (count)
	{
		ret = resolve_name_one(clean, 1, servers, count, cancel, deadline,
				       addresses);
		if (ret == 0 && !*addresses)
			ret = resolve_name_one(clean, 28, servers, count, cancel,
					       deadline, addresses);
		for (guint i = 0; ret != 0 && !*addresses && i < search_count; i++)
		{
			gchar *fqdn = g_strdup_printf("%s.%s", clean, search[i]);

			ret = resolve_name_one(fqdn, 1, servers, count, cancel,
					       deadline, addresses);
			if (ret == 0 && !*addresses)
				ret = resolve_name_one(fqdn, 28, servers, count,
						       cancel, deadline, addresses);
			g_free(fqdn);
		}
	}
	if (servers != configured)
	{
		g_strfreev(servers);
		g_strfreev(search);
	}
	g_free(clean);
	if (*addresses)
		return 0;
	return ret == 0 ? AVERROR(EHOSTUNREACH) : ret;
}

