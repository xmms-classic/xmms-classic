#include "http_internal.h"

int http_raw_fill(FfHttpStream *stream, gint64 deadline)
{
	if (stream->raw_pos < stream->raw_len)
		return 1;
	stream->raw_pos = stream->raw_len = 0;
	int ret = ff_net_read(stream->conn, stream->raw, sizeof stream->raw,
			      stream->base.cancel, deadline);

	if (ret < 0)
		return ret;
	if (ret == 0)
		return 0;
	stream->raw_len = (gsize) ret;
	return 1;
}

int http_raw_get(FfHttpStream *stream, gint64 deadline, guint8 *byte)
{
	if (stream->raw_pos == stream->raw_len)
	{
		int ret = http_raw_fill(stream, deadline);

		if (ret <= 0)
			return ret;
	}
	*byte = stream->raw[stream->raw_pos++];
	return 1;
}

int http_raw_line(FfHttpStream *stream, gint64 deadline, gchar *line,
		    gsize limit)
{
	gsize length = 0;

	for (;;)
	{
		guint8 byte;

		int ret = http_raw_get(stream, deadline, &byte);

		if (ret <= 0)
			return ret < 0 ? ret : AVERROR(EIO);
		if (byte == '\n')
			break;
		if (byte != '\r')
		{
			if (length + 1 >= limit)
				return AVERROR(EOVERFLOW);
			line[length++] = (gchar) byte;
		}
	}
	line[length] = '\0';
	return 0;
}

int http_pump_body(FfHttpStream *stream, gint64 deadline);

static int pump_content_length(FfHttpStream *stream, gint64 deadline)
{
	if (stream->body_remaining == 0)
	{
		stream->response_done = TRUE;
		return 1;
	}
	gsize space = http_buffer_space(stream);

	if (space == 0)
		return 1;
	if (stream->raw_pos == stream->raw_len)
	{
		int ret = http_raw_fill(stream, deadline);

		if (ret < 0)
			return ret;
		if (ret == 0)
			return AVERROR(EIO);
	}
	gsize raw_avail = stream->raw_len - stream->raw_pos;
	guint64 remaining = (guint64) stream->body_remaining;
	gsize limit = (gsize) MIN((guint64) raw_avail, remaining);
	gsize took = http_icy_append(stream, stream->raw + stream->raw_pos,
				     limit);

	stream->raw_pos += took;
	stream->body_remaining -= (gint64) took;
	if (stream->body_remaining == 0)
		stream->response_done = TRUE;
	return 1;
}

static int pump_close_delimited(FfHttpStream *stream, gint64 deadline)
{
	gsize space = http_buffer_space(stream);

	if (space == 0)
		return 1;
	if (stream->raw_pos == stream->raw_len)
	{
		int ret = http_raw_fill(stream, deadline);

		if (ret < 0)
			return ret;
		if (ret == 0)
		{
			stream->clean_eof = TRUE;
			stream->response_done = TRUE;
			return 1;
		}
	}
	gsize limit = stream->raw_len - stream->raw_pos;
	gsize took = http_icy_append(stream, stream->raw + stream->raw_pos,
				     limit);

	stream->raw_pos += took;
	return 1;
}

static int parse_chunk_size(const gchar *line, guint64 *size)
{
	const gchar *p = line;

	while (*p == ' ' || *p == '\t')
		p++;
	if (!g_ascii_isxdigit(*p))
		return AVERROR(EINVAL);
	guint64 value = 0;
	gsize digits = 0;

	while (g_ascii_isxdigit(*p))
	{
		gint digit = g_ascii_xdigit_value(*p++);

		if (value > (G_MAXUINT64 - (guint64) digit) / 16)
			return AVERROR(EOVERFLOW);
		value = value * 16 + (guint64) digit;
		digits++;
	}
	if (digits == 0)
		return AVERROR(EINVAL);
	*size = value;
	return 0;
}

static int consume_crlf(FfHttpStream *stream, gint64 deadline)
{
	guint8 first, second;
	int ret = http_raw_get(stream, deadline, &first);

	if (ret <= 0)
		return ret < 0 ? ret : AVERROR(EIO);
	ret = http_raw_get(stream, deadline, &second);
	if (ret <= 0)
		return ret < 0 ? ret : AVERROR(EIO);
	if (first != '\r' || second != '\n')
		return AVERROR(EINVAL);
	return 0;
}

static int pump_chunked(FfHttpStream *stream, gint64 deadline)
{
	gchar line[512];

	for (;;)
	{
		switch (stream->chunk_state)
		{
		case CHUNK_SIZE:
		{
			int ret = http_raw_line(stream, deadline, line, sizeof line);

			if (ret < 0)
				return ret;
			guint64 size = 0;

			ret = parse_chunk_size(line, &size);
			if (ret < 0)
				return ret;
			if (size == 0)
				stream->chunk_state = CHUNK_TRAILER;
			else
			{
				stream->chunk_left = size;
				stream->chunk_state = CHUNK_DATA;
			}
			break;
		}
		case CHUNK_DATA:
		{
			if (stream->chunk_left == 0)
			{
				stream->chunk_state = CHUNK_CRLF;
				break;
			}
			gsize space = http_buffer_space(stream);

			if (space == 0)
				return 1;
			if (stream->raw_pos == stream->raw_len)
			{
				int ret = http_raw_fill(stream, deadline);

				if (ret < 0)
					return ret;
				if (ret == 0)
					return AVERROR(EIO);
			}
			gsize limit = (gsize) MIN(
				(guint64)(stream->raw_len - stream->raw_pos),
				stream->chunk_left);
			gsize took = http_icy_append(
				stream, stream->raw + stream->raw_pos, limit);

			stream->raw_pos += took;
			stream->chunk_left -= took;
			if (stream->chunk_left == 0)
				stream->chunk_state = CHUNK_CRLF;
			break;
		}
		case CHUNK_CRLF:
		{
			int ret = consume_crlf(stream, deadline);

			if (ret < 0)
				return ret;
			stream->chunk_state = CHUNK_SIZE;
			break;
		}
		case CHUNK_TRAILER:
		{
			int ret = http_raw_line(stream, deadline, line, sizeof line);

			if (ret < 0)
				return ret;
			if (line[0] == '\0')
			{
				stream->chunk_state = CHUNK_DONE;
				stream->response_done = TRUE;
				return 1;
			}
			break;
		}
		case CHUNK_DONE:
			stream->response_done = TRUE;
			return 1;
		}
	}
}

int http_pump_body(FfHttpStream *stream, gint64 deadline)
{
	if (stream->response_done)
		return stream->chunked && stream->chunk_state != CHUNK_DONE ?
			pump_chunked(stream, deadline) : 1;
	if (stream->chunked)
		return pump_chunked(stream, deadline);
	if (stream->content_length >= 0)
		return pump_content_length(stream, deadline);
	return pump_close_delimited(stream, deadline);
}

int http_discard_body(FfHttpStream *stream, gint64 discard, gint64 deadline)
{
	while (discard > 0)
	{
		if (http_available(stream) == 0)
		{
			int ret = http_pump_body(stream, deadline);

			if (ret < 0)
				return ret;
			if (http_available(stream) == 0)
			{
				if (stream->response_done || stream->clean_eof)
					return AVERROR(EIO);
				continue;
			}
		}
		gsize take = MIN((guint64) discard, (guint64) http_available(stream));

		stream->begin += take;
		discard -= (gint64) take;
	}
	return 0;
}

int http_finish_open_response(FfHttpStream *stream, GUri *uri,
				ResponseInfo *info, gint64 deadline,
				gint64 range_start, gboolean prebuffer)
{
	const gchar *scheme = g_uri_get_scheme(uri);
	gboolean tls = g_ascii_strcasecmp(scheme, "https") == 0;
	gint port = g_uri_get_port(uri);

	if (port <= 0)
		port = tls ? 443 : 80;
	stream->chunked = info->chunked;
	stream->content_length = info->content_length;
	stream->body_remaining = info->content_length;
	stream->total_length = info->content_length;
	if (info->range_total >= 0)
		stream->total_length = info->range_total;
	if (info->icy_metaint > 0)
	{
		stream->icy_metaint = info->icy_metaint;
		stream->icy_audio_left = (guint64)info->icy_metaint;
		stream->icy_seen = TRUE;
		g_free(stream->icy_name);
		stream->icy_name = g_strdup(info->icy_name);
	}
	else
		http_icy_reset(stream);
	if (info->icy_name && *info->icy_name && !stream->icy_title)
	{
		gchar *name = g_utf8_validate(info->icy_name, -1, NULL) ?
			g_strdup(info->icy_name) :
			g_utf8_make_valid(info->icy_name, -1);

		g_strstrip(name);
		if (*name)
			http_icy_set_title(stream, name);
		g_free(name);
	}
	if (stream->chunked)
	{
		stream->chunk_state = CHUNK_SIZE;
		stream->content_length = -1;
		stream->body_remaining = -1;
	}
	else if (info->content_length == 0)
		stream->response_done = TRUE;
	if (info->status == 206)
	{
		if (info->range_start >= 0 && range_start > 0 &&
		    info->range_start != range_start)
			return AVERROR(EINVAL);
		stream->position = info->range_start >= 0 ?
			info->range_start : range_start;
	}
	else if (info->status == 200)
	{
		stream->position = 0;
		if (range_start > 0)
		{
			int ret = http_discard_body(stream, range_start, deadline);

			if (ret < 0)
				return ret;
			stream->position = range_start;
		}
	}
	stream->buffer_offset = stream->position;
	if (prebuffer && stream->prebuffer > 0)
	{
		while (http_available(stream) < stream->prebuffer &&
		       !stream->response_done && !stream->clean_eof)
		{
			gsize before = http_available(stream);
			int ret = http_pump_body(stream, deadline);

			if (ret < 0)
				return ret;
			if (http_available(stream) == before &&
			    !stream->response_done && !stream->clean_eof &&
			    http_buffer_space(stream) == 0)
				break;
		}
	}
	return 0;
}

