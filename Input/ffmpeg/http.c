#include "http_internal.h"

gint64 http_timeout_us(const FfHttpStream *stream)
{
	guint ms = stream->options.timeout_ms ?
		stream->options.timeout_ms : HTTP_DEFAULT_TIMEOUT_MS;

	return (gint64) ms * 1000;
}

static void free_options(FfHttpStream *stream)
{
	g_free(stream->proxy_host);
	g_free(stream->proxy_user);
	g_free(stream->proxy_pass);
	g_free(stream->ca_file);
	g_free(stream->dns_server);
}

static gboolean copy_options(FfHttpStream *stream, const FfHttpOptions *options)
{
	stream->options = *options;
	stream->proxy_host = g_strdup(options->proxy_host);
	stream->proxy_user = g_strdup(options->proxy_user);
	stream->proxy_pass = g_strdup(options->proxy_pass);
	stream->ca_file = g_strdup(options->ca_file);
	stream->dns_server = g_strdup(options->dns_server);
	stream->options.proxy_host = stream->proxy_host;
	stream->options.proxy_user = stream->proxy_user;
	stream->options.proxy_pass = stream->proxy_pass;
	stream->options.ca_file = stream->ca_file;
	stream->options.dns_server = stream->dns_server;
	return TRUE;
}

void http_reset_connection(FfHttpStream *stream)
{
	ff_net_close(stream->conn);
	stream->conn = NULL;
	stream->raw_pos = stream->raw_len = 0;
	stream->chunked = FALSE;
	stream->chunk_state = CHUNK_SIZE;
	stream->chunk_left = 0;
	stream->content_length = -1;
	stream->body_remaining = -1;
	stream->response_done = FALSE;
	stream->clean_eof = FALSE;
	http_icy_reset(stream);
}

void http_reset_response(FfHttpStream *stream)
{
	http_reset_connection(stream);
	stream->begin = stream->end = 0;
	stream->buffer_offset = 0;
}

gsize http_available(const FfHttpStream *stream)
{
	return stream->end - stream->begin;
}

static void compact_buffer(FfHttpStream *stream)
{
	if (stream->begin == 0 || stream->end < stream->capacity)
		return;
	stream->buffer_offset += stream->begin;
	memmove(stream->buffer, stream->buffer + stream->begin,
		stream->end - stream->begin);
	stream->end -= stream->begin;
	stream->begin = 0;
}

gsize http_buffer_space(FfHttpStream *stream)
{
	compact_buffer(stream);
	return stream->capacity - stream->end;
}

static int open_response(FfHttpStream *stream, gint64 deadline,
			 gint64 range_start, gboolean prebuffer)
{
	g_autofree gchar *current = g_strdup(stream->url);
	guint redirects = 0;

	for (;;)
	{
		GError *error = NULL;
		GUri *uri = g_uri_parse(current,
					G_URI_FLAGS_ENCODED_PATH |
					G_URI_FLAGS_ENCODED_QUERY, &error);

		if (!uri)
		{
			g_clear_error(&error);
			return AVERROR(EINVAL);
		}
		if (!http_uri_supported(uri) || !g_uri_get_host(uri) ||
		    !*g_uri_get_host(uri))
		{
			g_uri_unref(uri);
			return AVERROR(EINVAL);
		}
		ResponseInfo info = { 0 };
		gboolean got_headers = FALSE;
		int ret = 0;

		for (guint attempt = 0; attempt < HTTP_ATTEMPTS; attempt++)
		{
			int attempt_ret = http_open_request(stream, uri, deadline,
						       range_start, &info,
						       &got_headers);
			if (attempt_ret == 0)
			{
				ret = 0;
				break;
			}
			ret = attempt_ret;
			if (got_headers || attempt_ret == AVERROR_EXIT ||
			    attempt_ret == AVERROR(ETIMEDOUT))
				break;
			if (!ff_interrupted(stream->base.cancel) &&
			    g_get_monotonic_time() < deadline)
				http_reset_connection(stream);
			http_free_response_info(&info);
			memset(&info, 0, sizeof info);
		}
		if (ret < 0)
		{
			http_free_response_info(&info);
			g_uri_unref(uri);
			return ret;
		}
		if (info.status >= 300 && info.status < 400)
		{
			if (!info.location || !*info.location)
			{
				http_free_response_info(&info);
				g_uri_unref(uri);
				return AVERROR(EINVAL);
			}
			if (redirects >= HTTP_MAX_REDIRECTS)
			{
				http_free_response_info(&info);
				g_uri_unref(uri);
				return AVERROR(ELOOP);
			}
			g_autofree gchar *base = g_uri_to_string_partial(
				uri, G_URI_HIDE_USERINFO |
				G_URI_HIDE_FRAGMENT);
			g_autofree gchar *next = g_uri_resolve_relative(
				base, info.location,
				G_URI_FLAGS_ENCODED_PATH |
				G_URI_FLAGS_ENCODED_QUERY, &error);

			if (!next)
			{
				g_clear_error(&error);
				http_free_response_info(&info);
				g_uri_unref(uri);
				return AVERROR(EINVAL);
			}
			g_free(current);
			current = g_strdup(next);
			redirects++;
			http_free_response_info(&info);
			g_uri_unref(uri);
			http_reset_response(stream);
			continue;
		}
		if (info.status < 200 || info.status >= 300)
		{
			int status = info.status;

			http_free_response_info(&info);
			g_uri_unref(uri);
			return status == 401 || status == 403 || status == 407 ?
				AVERROR(EACCES) : AVERROR(EIO);
		}
		ret = http_finish_open_response(stream, uri, &info, deadline,
					   range_start, prebuffer);
		http_free_response_info(&info);
		g_uri_unref(uri);
		return ret;
	}
}

static int stream_reconnect(FfHttpStream *stream)
{
	int ret = AVERROR(EIO);

	if (!stream->icy_seen)
		return ret;
	while (stream->reconnect_attempts < HTTP_RECONNECT_LIMIT)
	{
		if (ff_interrupted(stream->base.cancel))
			return AVERROR_EXIT;
		stream->reconnect_attempts++;
		http_reset_response(stream);
		stream->error = 0;
		gint64 deadline = g_get_monotonic_time() +
			http_timeout_us(stream);

		ret = open_response(stream, deadline, 0, FALSE);
		if (ret == 0)
		{
			/* A reconnected stream starts a new body at position 0. */
			stream->save_offset = stream->position;
			return ret;
		}
		if (ret == AVERROR_EXIT)
			return ret;
	}
	return ret;
}

int ff_http_stream_open(const char *url, const FfHttpOptions *options,
			FfCancel *cancel, FfHttpStream **out)
{
	*out = NULL;
	if (!url || !*url || !options)
		return AVERROR(EINVAL);
	if (ff_interrupted(cancel))
		return AVERROR_EXIT;
	if (strpbrk(url, "\r\n"))
		return AVERROR(EINVAL);
	GError *error = NULL;
	GUri *uri = g_uri_parse(url, G_URI_FLAGS_ENCODED_PATH |
				G_URI_FLAGS_ENCODED_QUERY, &error);

	if (!uri)
	{
		g_clear_error(&error);
		return AVERROR(EINVAL);
	}
	gboolean valid = http_uri_supported(uri) && g_uri_get_host(uri) &&
		*g_uri_get_host(uri);
	g_uri_unref(uri);
	if (!valid)
		return AVERROR(EINVAL);
	FfHttpStream *stream = g_new0(FfHttpStream, 1);

	stream->base.cancel = cancel;
	stream->base.remaining = FF_DEFAULT_PROBE_LIMIT;
	stream->save_fd = -1;
	copy_options(stream, options);
	stream->url = g_strdup(url);
	gint buffer_kb = options->buffer_kb > 0 ? options->buffer_kb : 128;
	buffer_kb = CLAMP(buffer_kb, 1, 4096);
	stream->capacity = (gsize) buffer_kb * 1024;
	stream->buffer = g_malloc(stream->capacity);
	stream->header = g_malloc(HTTP_HEADER_LIMIT + 1);
	gint percent = CLAMP(options->prebuffer_percent, 0, 100);

	stream->prebuffer = (stream->capacity * (gsize) percent) / 100;
	if (options->save_dir && *options->save_dir)
		http_save_open(stream, options->save_dir);
	gint64 deadline = g_get_monotonic_time() + http_timeout_us(stream);
	int ret = open_response(stream, deadline, 0, TRUE);

	if (ret < 0)
	{
		http_save_close(stream, TRUE);
		stream->error = ret;
		ff_http_stream_destroy(stream);
		return ret;
	}
	*out = stream;
	return 0;
}

int ff_http_stream_read(FfHttpStream *stream, guint8 *buffer, int size)
{
	if (!stream || !buffer || size <= 0)
		return AVERROR(EINVAL);
	for (;;)
	{
		if (ff_interrupted(stream->base.cancel))
			return AVERROR_EXIT;
		if (stream->error < 0)
			return stream->error;
		if (stream->base.remaining == 0)
			return 0;
		if (stream->base.remaining > 0 &&
		    (gint64) size > stream->base.remaining)
			size = (int) stream->base.remaining;
		if (http_available(stream) == 0 && !stream->response_done &&
		    !stream->clean_eof)
		{
			gint64 deadline = g_get_monotonic_time() +
				http_timeout_us(stream);

			while (http_available(stream) == 0 &&
			       !stream->response_done && !stream->clean_eof)
			{
				gsize before = http_available(stream);
				int ret = http_pump_body(stream, deadline);

				if (ret < 0)
				{
					if (stream->icy_seen &&
					    stream->reconnect_attempts <
						HTTP_RECONNECT_LIMIT)
					{
						ret = stream_reconnect(stream);
						if (ret == 0)
						{
							deadline = g_get_monotonic_time() +
								http_timeout_us(stream);
							continue;
						}
					}
					stream->error = ret;
					return ret;
				}
				if (http_available(stream) == before &&
				    http_buffer_space(stream) == 0)
					break;
			}
		}
		if (http_available(stream) == 0)
		{
			if (stream->icy_seen && stream->clean_eof &&
			    stream->reconnect_attempts < HTTP_RECONNECT_LIMIT)
			{
				int ret = stream_reconnect(stream);

				if (ret == 0)
					continue;
				stream->error = ret;
				return ret;
			}
			if (stream->error < 0)
				return stream->error;
			return stream->response_done || stream->clean_eof ?
				0 : AVERROR(EIO);
		}
		int count = (int) MIN((gsize) size,
				      http_available(stream));

		gint64 position = stream->position;

		memcpy(buffer, stream->buffer + stream->begin, (gsize) count);
		stream->begin += (gsize) count;
		stream->position += count;
		if (stream->base.remaining > 0)
			stream->base.remaining -= count;
		if (stream->save_fd >= 0)
		{
			gint64 end = position + count;

			if (position > stream->save_offset)
				stream->save_offset = position;
			if (end > stream->save_offset)
			{
				gint64 skip = stream->save_offset - position;

				http_save_audio(stream, buffer + skip,
						(gsize)(count - skip));
				stream->save_offset = end;
			}
		}
		return count;
	}
}

gint64 ff_http_stream_size(FfHttpStream *stream)
{
	if (!stream || stream->icy_seen)
		return -1;
	return stream->total_length >= 0 ? stream->total_length : -1;
}

int64_t ff_http_stream_seek(FfHttpStream *stream, int64_t offset, int whence)
{
	if (!stream)
		return AVERROR(EINVAL);
	if (ff_interrupted(stream->base.cancel))
		return AVERROR_EXIT;
	if (whence == AVSEEK_SIZE)
	{
		gint64 size = ff_http_stream_size(stream);

		return size >= 0 ? size : AVERROR(ENOSYS);
	}
	whence &= ~AVSEEK_FORCE;
	int64_t target;

	switch (whence)
	{
	case SEEK_SET:
		target = offset;
		break;
	case SEEK_CUR:
		target = stream->position + offset;
		break;
	case SEEK_END:
	{
		gint64 size = ff_http_stream_size(stream);

		if (size < 0)
			return AVERROR(ENOSYS);
		target = size + offset;
		break;
	}
	default:
		return AVERROR(EINVAL);
	}
	if (target < 0)
		return AVERROR(EINVAL);
	if (target == stream->position)
		return target;
	if (target >= stream->buffer_offset &&
	    target <= stream->buffer_offset + (gint64) stream->end)
	{
		stream->begin = (gsize) (target - stream->buffer_offset);
		stream->position = target;
		stream->error = 0;
		return target;
	}
	if ((stream->icy_seen || stream->total_length < 0) &&
	    target != 0 && target >= stream->position)
		return AVERROR(ENOSYS);
	gint64 deadline = g_get_monotonic_time() + http_timeout_us(stream);

	http_reset_response(stream);
	stream->error = 0;
	int ret = open_response(stream, deadline, target, FALSE);

	if (ret < 0)
	{
		stream->error = ret;
		return ret;
	}
	if (stream->position != target)
	{
		stream->error = AVERROR(EINVAL);
		return stream->error;
	}
	return target;
}

void ff_http_stream_destroy(FfHttpStream *stream)
{
	if (!stream)
		return;
	http_reset_connection(stream);
	http_save_close(stream, FALSE);
	free_options(stream);
	g_free(stream->icy_title);
	g_free(stream->url);
	g_free(stream->buffer);
	g_free(stream->header);
	g_free(stream);
}
