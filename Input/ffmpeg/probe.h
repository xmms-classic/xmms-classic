#ifndef XMMS_FFMPEG_PROBE_H
#define XMMS_FFMPEG_PROBE_H

#include "input.h"
#include "../input-tags.h"

typedef struct
{
	const char *demuxer;
	enum AVCodecID codec;
	int max_channels;
} FfFormatPolicy;

typedef struct
{
	const char *demuxers;
	/* A non-NULL formats pointer is a null-terminated eligibility allowlist. */
	const FfFormatPolicy *formats;
	const AVInputFormat *(*identify)(AVIOContext *io, gboolean *bounded,
					 gint64 *probe_limit);
	gboolean (*validate)(AVIOContext *io, const AVInputFormat *format);
	gboolean (*accepts)(const AVInputFormat *format, enum AVCodecID codec);
	gboolean metadata_only;
	gboolean (*duration_from_header)(const AVInputFormat *format);
} FfPolicy;

typedef struct
{
	AVFormatContext *format;
	AVIOContext *io;
	void (*io_free)(void *);
	int stream_index;
	InputTags tags;
	gint64 duration_ms, bitrate_bps; /* -1 when unknown */
	int sample_rate, channels;
} FfInput;

const FfFormatPolicy *ff_policy_find_format(const FfPolicy *policy,
					    const AVInputFormat *format,
					    enum AVCodecID codec);
gboolean ff_policy_accepts(const FfPolicy *policy, const AVInputFormat *format,
			   enum AVCodecID codec);

gboolean ff_validate_mp4_boxes(AVIOContext *io);

gint64 ff_metadata_duration_ms(gint64 duration, AVRational time_base);
gint64 ff_metadata_format_duration_ms(gint64 duration);
gint64 ff_metadata_bitrate_bps(gint64 bitrate);
int ff_metadata_duration_int(gint64 duration_ms);
int ff_metadata_bitrate_int(gint64 bitrate_bps);

int ff_input_open(const char *path, const FfPolicy *policy, FfCancel *cancel,
		  FfInput **out);
void ff_input_close(FfInput *input);

#endif
