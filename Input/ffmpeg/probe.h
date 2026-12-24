#ifndef XMMS_FFMPEG_PROBE_H
#define XMMS_FFMPEG_PROBE_H

#include "input.h"
#include "../input-tags.h"

/* identify() can override the default post-identification read budget. */
typedef struct
{
	const char *demuxers;
	const AVInputFormat *(*identify)(AVIOContext *io, gboolean *bounded,
					 gint64 *probe_limit);
	gboolean (*validate)(AVIOContext *io, const AVInputFormat *format);
	gboolean (*accepts)(const AVInputFormat *format, enum AVCodecID codec);
	gboolean metadata_only;
	gboolean duration_from_header;
} FfPolicy;

typedef struct
{
	AVFormatContext *format;
	AVIOContext *io;
	int stream_index;
	InputTags tags;
	gint64 duration_ms, bitrate_bps; /* -1 when unknown */
	int sample_rate, channels;
} FfInput;

gboolean ff_policy_accepts(const FfPolicy *policy, const AVInputFormat *format,
			   enum AVCodecID codec);

int ff_input_open(const char *path, const FfPolicy *policy, FfCancel *cancel,
		  FfInput **out);
void ff_input_close(FfInput *input);

#endif
