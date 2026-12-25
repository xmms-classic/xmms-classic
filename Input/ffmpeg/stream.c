#include "stream.h"
#include "io.h"

#include <string.h>
#include <libavutil/error.h>
#include <libavutil/mem.h>

static int http_read_cb(void *opaque, uint8_t *buffer, int size)
{
	FfHttpStream *stream = opaque;
	int ret = ff_http_stream_read(stream, buffer, size);

	if (ret > 0)
		return ret;
	if (ret == 0)
		return AVERROR_EOF;
	return ret;
}

static int64_t http_seek_cb(void *opaque, int64_t offset, int whence)
{
	return ff_http_stream_seek(opaque, offset, whence);
}

static void http_stream_free(void *opaque)
{
	ff_http_stream_destroy(opaque);
}

int ff_input_open_url(const char *url, const FfPolicy *policy,
		      const FfHttpOptions *options, FfCancel *cancel,
		      FfInput **out)
{
	*out = NULL;
	ff_log_init();
	if (ff_interrupted(cancel))
		return AVERROR_EXIT;
	if (!url || !*url || !policy || !options || !policy->identify ||
	    (!policy->demuxers && !policy->formats))
		return AVERROR(EINVAL);
	const gchar *scheme = g_uri_peek_scheme(url);

	if (!scheme || (g_ascii_strcasecmp(scheme, "http") != 0 &&
			g_ascii_strcasecmp(scheme, "https") != 0))
		return AVERROR(EINVAL);
	FfHttpStream *stream = NULL;
	int ret = ff_http_stream_open(url, options, cancel, &stream);

	if (ret < 0)
		return ret;
	uint8_t *buffer = av_malloc(FF_IO_BUFFER);
	AVIOContext *io = buffer ? avio_alloc_context(
		buffer, FF_IO_BUFFER, 0, stream, http_read_cb, NULL,
		http_seek_cb) : NULL;

	if (!io)
	{
		av_free(buffer);
		ff_http_stream_destroy(stream);
		return AVERROR(ENOMEM);
	}
	io->seekable = AVIO_SEEKABLE_NORMAL;
	ret = ff_input_open_io(io, policy, cancel, http_stream_free, out);
	if (ret < 0)
		return ret;
	return 0;
}
