#include "policy.h"

#include <string.h>

#define FFAUDIO_DEMUXER_WAV "wav"
#define FFAUDIO_DEMUXER_FLAC "flac"
#define FFAUDIO_DEMUXER_MP3 "mp3"
#define FFAUDIO_DEMUXER_OGG "ogg"

static const guint8 wav_header[12] = {
	'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E'
};
static const guint8 wav_header_mask[12] = {
	0xff, 0xff, 0xff, 0xff, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff
};
static const guint8 flac_header[12] = {
	'f', 'L', 'a', 'C', 0, 0, 0, 34, 0, 0, 0, 0
};
static const guint8 flac_header_mask[12] = {
	0xff, 0xff, 0xff, 0xff, 0x7f, 0xff, 0xff, 0xff, 0, 0, 0, 0
};
/* MPEG audio frame sync: eleven set bits, then a nonzero layer field in
 * the second byte. Three entries cover layers I-III; ADTS AAC shares the
 * sync bits but always carries layer zero, so it cannot match. */
static const guint8 mp3_frame_mask[2] = { 0xff, 0xee };
static const guint8 mp3_frame_header1[2] = { 0xff, 0xe2 };
static const guint8 mp3_frame_header2[2] = { 0xff, 0xe4 };
static const guint8 mp3_frame_header3[2] = { 0xff, 0xe6 };
/* MP3 files written by most taggers start with an ID3v2 tag. */
static const guint8 mp3_id3_header[3] = { 'I', 'D', '3' };
static const guint8 mp3_id3_mask[3] = { 0xff, 0xff, 0xff };
/* Ogg page capture pattern plus the fixed page version byte. Ogg Opus
 * shares this signature and is rejected later by the codec allowlist. */
static const guint8 ogg_header[5] = { 'O', 'g', 'g', 'S', 0 };
static const guint8 ogg_header_mask[5] = { 0xff, 0xff, 0xff, 0xff, 0xff };

const FfAudioContainerPolicy ffaudio_containers[] = {
	{
		.demuxer = FFAUDIO_DEMUXER_WAV,
		.header = wav_header,
		.header_mask = wav_header_mask,
		.header_size = sizeof wav_header,
		.probe_limit = FFAUDIO_WAV_PROBE_LIMIT,
		.bounded = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_FLAC,
		.header = flac_header,
		.header_mask = flac_header_mask,
		.header_size = sizeof flac_header,
		.probe_limit = FFAUDIO_FLAC_PROBE_LIMIT,
		.bounded = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MP3,
		.header = mp3_frame_header1,
		.header_mask = mp3_frame_mask,
		.header_size = sizeof mp3_frame_header1,
		.probe_limit = FFAUDIO_MP3_PROBE_LIMIT,
		.bounded = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MP3,
		.header = mp3_frame_header2,
		.header_mask = mp3_frame_mask,
		.header_size = sizeof mp3_frame_header2,
		.probe_limit = FFAUDIO_MP3_PROBE_LIMIT,
		.bounded = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MP3,
		.header = mp3_frame_header3,
		.header_mask = mp3_frame_mask,
		.header_size = sizeof mp3_frame_header3,
		.probe_limit = FFAUDIO_MP3_PROBE_LIMIT,
		.bounded = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MP3,
		.header = mp3_id3_header,
		.header_mask = mp3_id3_mask,
		.header_size = sizeof mp3_id3_header,
		.probe_limit = FFAUDIO_MP3_PROBE_LIMIT,
		.bounded = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_OGG,
		.header = ogg_header,
		.header_mask = ogg_header_mask,
		.header_size = sizeof ogg_header,
		.probe_limit = FFAUDIO_OGG_PROBE_LIMIT,
		.bounded = TRUE,
	},
	{ NULL, NULL, NULL, 0, 0, FALSE },
};

const guint ffaudio_container_count = G_N_ELEMENTS(ffaudio_containers) - 1;

const FfFormatPolicy ffaudio_formats[] = {
	{ FFAUDIO_DEMUXER_WAV, AV_CODEC_ID_PCM_U8, 2 },
	{ FFAUDIO_DEMUXER_WAV, AV_CODEC_ID_PCM_S16LE, 2 },
	{ FFAUDIO_DEMUXER_WAV, AV_CODEC_ID_PCM_S24LE, 2 },
	{ FFAUDIO_DEMUXER_WAV, AV_CODEC_ID_PCM_S32LE, 2 },
	{ FFAUDIO_DEMUXER_WAV, AV_CODEC_ID_PCM_F32LE, 2 },
	{ FFAUDIO_DEMUXER_WAV, AV_CODEC_ID_PCM_F64LE, 2 },
	{ FFAUDIO_DEMUXER_WAV, AV_CODEC_ID_PCM_ALAW, 2 },
	{ FFAUDIO_DEMUXER_WAV, AV_CODEC_ID_PCM_MULAW, 2 },
	{ FFAUDIO_DEMUXER_FLAC, AV_CODEC_ID_FLAC, 2 },
	{ FFAUDIO_DEMUXER_MP3, AV_CODEC_ID_MP3, 2 },
	/* Ogg Opus shares the container but is not on the allowlist, so it
	 * stays rejected even though the demuxer can parse it. */
	{ FFAUDIO_DEMUXER_OGG, AV_CODEC_ID_VORBIS, 2 },
	{ NULL, AV_CODEC_ID_NONE, 0 },
};

const guint ffaudio_format_count = G_N_ELEMENTS(ffaudio_formats) - 1;

static const AVInputFormat *ffaudio_identify(AVIOContext *io, gboolean *bounded,
					     gint64 *probe_limit)
{
	guint8 header[12];

	if (avio_read(io, header, sizeof header) != sizeof header)
		return NULL;
	for (guint i = 0; i < ffaudio_container_count; i++)
	{
		const FfAudioContainerPolicy *container = &ffaudio_containers[i];
		gboolean matches = TRUE;

		if (container->header_size > sizeof header)
			continue;
		for (gsize j = 0; j < container->header_size; j++)
			if ((header[j] & container->header_mask[j]) !=
			    (container->header[j] & container->header_mask[j]))
			{
				matches = FALSE;
				break;
			}
		if (!matches)
			continue;
		const AVInputFormat *format =
			av_find_input_format(container->demuxer);

		if (format)
		{
			*bounded = container->bounded;
			*probe_limit = container->probe_limit;
		}
		return format;
	}
	return NULL;
}

const FfPolicy ffaudio_policy = {
	.formats = ffaudio_formats,
	.identify = ffaudio_identify,
	.duration_from_header = TRUE,
};
