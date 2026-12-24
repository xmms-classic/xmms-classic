#ifndef XMMS_FFAUDIO_POLICY_H
#define XMMS_FFAUDIO_POLICY_H

#include "../ffmpeg/probe.h"

#define FFAUDIO_WAV_PROBE_LIMIT (256 * 1024)
#define FFAUDIO_FLAC_PROBE_LIMIT (4 * 1024 * 1024)
/* Room for a large ID3v2 tag with album art before the first frame. */
#define FFAUDIO_MP3_PROBE_LIMIT (4 * 1024 * 1024)
/* Ogg pages are small; Vorbis headers and comments fit well below 256 KiB. */
#define FFAUDIO_OGG_PROBE_LIMIT (256 * 1024)

typedef struct
{
	const char *demuxer;
	const guint8 *header;
	const guint8 *header_mask;
	gsize header_size;
	gint64 probe_limit;
	gboolean bounded;
} FfAudioContainerPolicy;

extern const FfAudioContainerPolicy ffaudio_containers[];
extern const guint ffaudio_container_count;
extern const FfFormatPolicy ffaudio_formats[];
extern const guint ffaudio_format_count;
extern const FfPolicy ffaudio_policy;

#endif
