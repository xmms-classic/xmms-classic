#ifndef XMMS_FFMPEG_STREAM_H
#define XMMS_FFMPEG_STREAM_H

#include "net.h"
#include "probe.h"

typedef struct FfHttpStream FfHttpStream;

int ff_http_stream_open(const char *url, const FfHttpOptions *options,
			FfCancel *cancel, FfHttpStream **out);
int ff_http_stream_read(FfHttpStream *stream, guint8 *buffer, int size);
gint64 ff_http_stream_size(FfHttpStream *stream);
int64_t ff_http_stream_seek(FfHttpStream *stream, int64_t offset, int whence);
void ff_http_stream_destroy(FfHttpStream *stream);

int ff_input_open_url(const char *url, const FfPolicy *policy,
		      const FfHttpOptions *options, FfCancel *cancel,
		      FfInput **out);

#endif
