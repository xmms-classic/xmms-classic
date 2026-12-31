#include "http_internal.h"

static gchar *trim_value(gchar *value)
{
	while (*value == ' ' || *value == '\t')
		value++;
	gsize len = strlen(value);

	while (len > 0 && (value[len - 1] == ' ' || value[len - 1] == '\t'))
		value[--len] = '\0';
	return value;
}

static gboolean parse_i64(const gchar *text, gint64 *out)
{
	if (!text || !*text)
		return FALSE;
	for (const gchar *p = text; *p; p++)
		if (!g_ascii_isdigit(*p))
			return FALSE;
	guint64 value = g_ascii_strtoull(text, NULL, 10);

	if (value > G_MAXINT64)
		return FALSE;
	*out = (gint64) value;
	return TRUE;
}

static void parse_content_range(gchar *value, gint64 *start, gint64 *total)
{
	if (g_ascii_strncasecmp(value, "bytes ", 6) != 0)
		return;
	gchar *range = value + 6;
	gchar *dash = strchr(range, '-');
	gchar *slash = strchr(range, '/');

	if (!dash)
		return;
	*dash = '\0';
	gint64 s = 0;

	if (parse_i64(range, &s))
		*start = s;
	if (!slash)
		return;
	*slash = '\0';
	gint64 t = 0;

	if (parse_i64(slash + 1, &t))
		*total = t;
}

static int parse_response_header(FfHttpStream *stream, ResponseInfo *info)
{
	gchar *line = (gchar *) stream->header;
	gchar *end = strstr(line, "\r\n");

	if (!end)
		return AVERROR(EINVAL);
	*end = '\0';
	if (g_ascii_strncasecmp(line, "HTTP/", 5) != 0 &&
	    g_ascii_strncasecmp(line, "ICY ", 4) != 0)
		return AVERROR(EINVAL);
	gchar *space = strchr(line, ' ');

	if (!space || strlen(space + 1) < 3)
		return AVERROR(EINVAL);
	gint status = 0;

	for (int i = 0; i < 3; i++)
		if (!g_ascii_isdigit(space[1 + i]))
			return AVERROR(EINVAL);
	status = (space[1] - '0') * 100 + (space[2] - '0') * 10 +
		(space[3] - '0');
	if (status < 100 || status > 599)
		return AVERROR(EINVAL);
	info->status = status;
	info->content_length = -1;
	info->range_start = -1;
	info->range_total = -1;
	info->icy_metaint = 0;
	gchar *cursor = end + 2;

	while (*cursor)
	{
		gchar *next = strstr(cursor, "\r\n");

		if (!next)
			return AVERROR(EINVAL);
		*next = '\0';
		if (!*cursor)
			break;
		gchar *colon = strchr(cursor, ':');

		if (!colon)
			return AVERROR(EINVAL);
		gsize name_len = (gsize) (colon - cursor);
		gchar *value = trim_value(colon + 1);

		if (name_len == 8 &&
		    g_ascii_strncasecmp(cursor, "Location", 8) == 0)
		{
			g_free(info->location);
			info->location = g_strdup(value);
		}
		else if (name_len == 14 &&
			 g_ascii_strncasecmp(cursor, "Content-Length", 14) == 0)
		{
			gint64 length = 0;

			if (!parse_i64(value, &length))
				return AVERROR(EINVAL);
			info->content_length = length;
		}
		else if (name_len == 17 &&
			 g_ascii_strncasecmp(cursor, "Transfer-Encoding", 17) == 0)
		{
			gchar **tokens = g_strsplit(value, ",", -1);

			for (guint i = 0; tokens[i]; i++)
			{
				gchar *token = trim_value(tokens[i]);

				if (g_ascii_strcasecmp(token, "chunked") == 0)
					info->chunked = TRUE;
				else if (*token &&
					 g_ascii_strcasecmp(token, "identity") != 0)
				{
					g_strfreev(tokens);
					return AVERROR(ENOSYS);
				}
			}
			g_strfreev(tokens);
		}
		else if (name_len == 13 &&
			 g_ascii_strncasecmp(cursor, "Content-Range", 13) == 0)
			parse_content_range(value, &info->range_start,
					    &info->range_total);
		else if (name_len == 11 &&
			 g_ascii_strncasecmp(cursor, "icy-metaint", 11) == 0)
		{
			gint64 metaint = 0;

			if (!parse_i64(value, &metaint) || metaint <= 0 ||
			    metaint > ICY_METAINT_MAX)
				return AVERROR(EINVAL);
			info->icy_metaint = metaint;
		}
		else if (name_len == 8 &&
			 g_ascii_strncasecmp(cursor, "icy-name", 8) == 0)
		{
			g_free(info->icy_name);
			info->icy_name = g_strndup(value, ICY_TITLE_MAX);
		}
		cursor = next + 2;
	}
	return 0;
}

void http_free_response_info(ResponseInfo *info)
{
	g_free(info->location);
	info->location = NULL;
	g_free(info->icy_name);
	info->icy_name = NULL;
}

int http_read_response_headers(FfHttpStream *stream, gint64 deadline,
				 ResponseInfo *info)
{
	for (;;)
	{
		gsize length = 0;
		unsigned state = 0;

		while (state < 4)
		{
			guint8 byte;

			int ret = http_raw_get(stream, deadline, &byte);

			if (ret <= 0)
				return ret < 0 ? ret : AVERROR(EIO);
			if (length >= HTTP_HEADER_LIMIT)
				return AVERROR(EOVERFLOW);
			stream->header[length++] = byte;
			if (byte == '\r')
			{
				if (state == 0 || state == 2)
					state++;
				else
					state = 1;
			}
			else if (byte == '\n')
			{
				if (state == 1 || state == 3)
					state++;
				else
					state = 0;
			}
			else
				state = 0;
		}
		stream->header[length] = '\0';
		memset(info, 0, sizeof *info);
		int ret = parse_response_header(stream, info);

		if (ret < 0)
			return ret;
		if (info->status >= 100 && info->status < 200 &&
		    info->status != 101)
		{
			http_free_response_info(info);
			continue;
		}
		return 0;
	}
}

gboolean http_uri_supported(GUri *uri)
{
	const gchar *scheme = g_uri_get_scheme(uri);

	return scheme &&
		(g_ascii_strcasecmp(scheme, "http") == 0 ||
		 g_ascii_strcasecmp(scheme, "https") == 0);
}

static gchar *request_target(GUri *uri, gboolean absolute)
{
	const gchar *path = g_uri_get_path(uri);
	const gchar *query = g_uri_get_query(uri);
	gchar *origin = g_strdup_printf("%s%s%s",
		(path && *path) ? path : "/",
		(query && *query) ? "?" : "",
		(query && *query) ? query : "");

	if (!absolute)
		return origin;
	gchar *full = g_uri_join(G_URI_FLAGS_ENCODED_PATH |
				 G_URI_FLAGS_ENCODED_QUERY,
				 g_uri_get_scheme(uri), NULL,
				 g_uri_get_host(uri), g_uri_get_port(uri),
				 (path && *path) ? path : "/", query, NULL);

	g_free(origin);
	return full;
}

static void append_basic(GString *request, const char *header,
			 const char *userinfo)
{
	if (!userinfo)
		return;
	const gchar *colon = strchr(userinfo, ':');
	g_autofree gchar *credentials = colon ?
		g_strdup(userinfo) :
		g_strdup_printf("%s:", userinfo);
	g_autofree gchar *encoded = g_base64_encode(
		(const guchar *) credentials, strlen(credentials));

	g_string_append_printf(request, "%s: Basic %s\r\n", header, encoded);
}

static void append_host_header(GString *request, GUri *uri)
{
	const gchar *host = g_uri_get_host(uri);
	gint port = g_uri_get_port(uri);
	const gchar *scheme = g_uri_get_scheme(uri);
	gboolean tls = g_ascii_strcasecmp(scheme, "https") == 0;
	gint default_port = tls ? 443 : 80;
	gboolean bracket = host && strchr(host, ':') && host[0] != '[';

	if (port > 0 && port != default_port)
		g_string_append_printf(request, "Host: %s%s%s:%d\r\n",
				       bracket ? "[" : "", host,
				       bracket ? "]" : "", port);
	else
		g_string_append_printf(request, "Host: %s%s%s\r\n",
				       bracket ? "[" : "", host,
				       bracket ? "]" : "");
}

static int send_proxy_connect(FfHttpStream *stream, GUri *uri, gint64 deadline,
			      ResponseInfo *info)
{
	const gchar *host = g_uri_get_host(uri);
	gint port = g_uri_get_port(uri);

	if (port <= 0)
		port = g_ascii_strcasecmp(g_uri_get_scheme(uri), "https") == 0 ?
			443 : 80;
	GString *request = g_string_new(NULL);

	g_string_append_printf(request, "CONNECT %s:%d HTTP/1.1\r\n", host,
			       port);
	g_string_append_printf(request, "Host: %s:%d\r\n", host, port);
	g_string_append_printf(request, "User-Agent: XMMS Classic\r\n");
	if (stream->options.proxy_use_auth && stream->proxy_user &&
	    stream->proxy_pass)
	{
		g_autofree gchar *credentials = g_strdup_printf(
			"%s:%s", stream->proxy_user, stream->proxy_pass);
		g_autofree gchar *encoded = g_base64_encode(
			(const guchar *) credentials, strlen(credentials));

		g_string_append_printf(request,
				       "Proxy-Authorization: Basic %s\r\n",
				       encoded);
	}
	g_string_append(request, "\r\n");
	int ret = ff_net_write(stream->conn, (const guint8 *) request->str,
			       request->len, stream->base.cancel, deadline);

	g_string_free(request, TRUE);
	if (ret < 0)
		return ret;
	ret = http_read_response_headers(stream, deadline, info);
	if (ret < 0)
		return ret;
	if (info->status < 200 || info->status >= 300)
		return AVERROR(EACCES);
	if (stream->raw_pos < stream->raw_len)
		return AVERROR(EINVAL);
	return 0;
}

int http_open_request(FfHttpStream *stream, GUri *uri, gint64 deadline,
			gint64 range_start, ResponseInfo *info,
			gboolean *got_headers)
{
	const gchar *scheme = g_uri_get_scheme(uri);
	const gchar *host = g_uri_get_host(uri);
	gboolean tls = g_ascii_strcasecmp(scheme, "https") == 0;
	gint port = g_uri_get_port(uri);
	gboolean use_proxy = stream->options.use_proxy;
	int ret = 0;

	if (!host || !*host || strpbrk(host, "\r\n"))
		return AVERROR(EINVAL);
	if (port <= 0)
		port = tls ? 443 : 80;
	if (port > 65535)
		return AVERROR(EINVAL);
	http_reset_connection(stream);
	if (use_proxy)
	{
		if (!stream->proxy_host || !*stream->proxy_host ||
		    strpbrk(stream->proxy_host, "\r\n") ||
		    port <= 0 || stream->options.proxy_port <= 0 ||
		    stream->options.proxy_port > 65535)
			return AVERROR(EINVAL);
		ret = ff_net_connect(stream->proxy_host,
				     (guint) stream->options.proxy_port, FALSE,
				     &stream->options, stream->base.cancel,
				     deadline, &stream->conn);
		if (ret < 0)
			return ret;
		if (tls)
		{
			ret = send_proxy_connect(stream, uri, deadline, info);
			if (ret < 0)
				return ret;
			if (info->status < 200 || info->status >= 300)
				return AVERROR(EACCES);
			http_free_response_info(info);
			memset(info, 0, sizeof *info);
			stream->raw_pos = stream->raw_len = 0;
			ret = ff_net_start_tls(stream->conn, host, (guint) port,
					       &stream->options,
					       stream->base.cancel, deadline);
			if (ret < 0)
				return ret;
		}
	}
	else
	{
		ret = ff_net_connect(host, (guint) port, tls,
				     &stream->options, stream->base.cancel,
				     deadline, &stream->conn);
		if (ret < 0)
			return ret;
	}
	gboolean absolute = use_proxy &&
		g_ascii_strcasecmp(scheme, "http") == 0;
	g_autofree gchar *target = request_target(uri, absolute);

	if (!target || strpbrk(target, "\r\n"))
		return AVERROR(EINVAL);
	GString *request = g_string_new(NULL);

	g_string_append_printf(request, "GET %s HTTP/1.1\r\n", target);
	append_host_header(request, uri);
	g_string_append(request, "User-Agent: XMMS Classic\r\n");
	g_string_append(request, "Accept: */*\r\n");
	if (!stream->options.disable_icy_metadata)
		g_string_append(request, "Icy-MetaData: 1\r\n");
	g_string_append(request, "Connection: close\r\n");
	if (range_start > 0)
		g_string_append_printf(request,
				       "Range: bytes=%lld-\r\n",
				       (long long) range_start);
	if (use_proxy && stream->options.proxy_use_auth &&
	    stream->proxy_user && stream->proxy_pass)
	{
		g_autofree gchar *credentials = g_strdup_printf(
			"%s:%s", stream->proxy_user, stream->proxy_pass);

		append_basic(request, "Proxy-Authorization", credentials);
	}
	const gchar *userinfo = g_uri_get_userinfo(uri);

	if (userinfo && (absolute || !use_proxy || tls))
		append_basic(request, "Authorization", userinfo);
	g_string_append(request, "\r\n");
	ret = ff_net_write(stream->conn, (const guint8 *) request->str,
			   request->len, stream->base.cancel, deadline);
	g_string_free(request, TRUE);
	if (ret < 0)
		return ret;
	ret = http_read_response_headers(stream, deadline, info);
	if (ret == 0)
		*got_headers = TRUE;
	return ret;
}

