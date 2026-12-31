#ifndef XMMS_FFAUDIO_POLICY_H
#define XMMS_FFAUDIO_POLICY_H

#include "../ffmpeg/probe.h"

#define FFAUDIO_WAV_PROBE_LIMIT (256 * 1024)
#define FFAUDIO_FLAC_PROBE_LIMIT (4 * 1024 * 1024)
/* Room for a large ID3v2 tag with album art before the first frame. */
#define FFAUDIO_MP3_PROBE_LIMIT (4 * 1024 * 1024)
#define FFAUDIO_OGG_PROBE_LIMIT (256 * 1024)
#define FFAUDIO_ADTS_PROBE_LIMIT (256 * 1024)
#define FFAUDIO_AIFF_PROBE_LIMIT (256 * 1024)
#define FFAUDIO_WAVPACK_PROBE_LIMIT (256 * 1024)
#define FFAUDIO_MPC_PROBE_LIMIT (256 * 1024)
#define FFAUDIO_AC3_PROBE_LIMIT (256 * 1024)
#define FFAUDIO_APE_PROBE_LIMIT (256 * 1024)
#define FFAUDIO_ASF_PROBE_LIMIT (4 * 1024 * 1024)

typedef enum
{
	FFAUDIO_CHECK_NONE,
	FFAUDIO_CHECK_MP4,
	FFAUDIO_CHECK_ID3_ADTS,
	FFAUDIO_CHECK_AC3,
	FFAUDIO_CHECK_EAC3,
	FFAUDIO_CHECK_APE,
	FFAUDIO_CHECK_ASF,
} FfAudioContainerCheck;

typedef struct
{
	const char *demuxer;
	const guint8 *header;
	const guint8 *header_mask;
	gsize header_size;
	gint64 probe_limit;
	gboolean bounded;
	gboolean header_duration;
	FfAudioContainerCheck check;
} FfAudioContainerPolicy;

extern const FfAudioContainerPolicy ffaudio_containers[];
extern const guint ffaudio_container_count;
extern const FfFormatPolicy ffaudio_formats[];
extern const guint ffaudio_format_count;
extern const FfPolicy ffaudio_policy;
gboolean ff_ape_header_supported(AVIOContext *io, const guint8 *header);
gboolean ff_validate_asf_header(AVIOContext *io);

#endif
