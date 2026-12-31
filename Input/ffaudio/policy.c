#include "policy.h"

#include <libavutil/intreadwrite.h>
#include <string.h>

#define FFAUDIO_DEMUXER_WAV "wav"
#define FFAUDIO_DEMUXER_FLAC "flac"
#define FFAUDIO_DEMUXER_MP3 "mp3"
#define FFAUDIO_DEMUXER_OGG "ogg"
#define FFAUDIO_DEMUXER_AAC "aac"
#define FFAUDIO_DEMUXER_MOV "mov"
#define FFAUDIO_DEMUXER_AIFF "aiff"
#define FFAUDIO_DEMUXER_WAVPACK "wv"
#define FFAUDIO_DEMUXER_MPC "mpc"
#define FFAUDIO_DEMUXER_MPC8 "mpc8"
#define FFAUDIO_DEMUXER_AC3 "ac3"
#define FFAUDIO_DEMUXER_EAC3 "eac3"
#define FFAUDIO_DEMUXER_APE "ape"
#define FFAUDIO_DEMUXER_ASF "asf"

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
static const guint8 mp3_frame_mask[2] = { 0xff, 0xe6 };
static const guint8 mp3_frame_header1[2] = { 0xff, 0xe2 };
static const guint8 mp3_frame_header2[2] = { 0xff, 0xe4 };
static const guint8 mp3_frame_header3[2] = { 0xff, 0xe6 };
static const guint8 id3_header[3] = { 'I', 'D', '3' };
static const guint8 id3_mask[3] = { 0xff, 0xff, 0xff };
static const guint8 adts_header[2] = { 0xff, 0xf0 };
static const guint8 adts_mask[2] = { 0xff, 0xf6 };
static const guint8 ogg_header[5] = { 'O', 'g', 'g', 'S', 0 };
static const guint8 ogg_header_mask[5] = { 0xff, 0xff, 0xff, 0xff, 0xff };
static const guint8 mp4_mask[12] = {
	0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff
};
static const guint8 mp4_iso_mask[12] = {
	0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xf0
};
static const guint8 mp4_m4a[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'M', '4', 'A', ' ' };
static const guint8 mp4_m4b[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'M', '4', 'B', ' ' };
static const guint8 mp4_m4v[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'M', '4', 'V', ' ' };
static const guint8 mp4_mp41[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'm', 'p', '4', '1' };
static const guint8 mp4_mp42[12] = {
	0, 0, 0, 0, 'f', 't', 'y', 'p', 'm', 'p', '4', '2'
};
static const guint8 mp4_isom[12] = {
	0, 0, 0, 0, 'f', 't', 'y', 'p', 'i', 's', 'o', 'm'
};
static const guint8 mp4_dash[12] = {
	0, 0, 0, 0, 'f', 't', 'y', 'p', 'd', 'a', 's', 'h'
};
static const guint8 mp4_iso[12] = {
	0, 0, 0, 0, 'f', 't', 'y', 'p', 'i', 's', 'o', '0'
};
static const guint8 aiff_header[12] = {
	'F', 'O', 'R', 'M', 0, 0, 0, 0, 'A', 'I', 'F', 'F'
};
static const guint8 aifc_header[12] = {
	'F', 'O', 'R', 'M', 0, 0, 0, 0, 'A', 'I', 'F', 'C'
};
static const guint8 form_header_mask[12] = {
	0xff, 0xff, 0xff, 0xff, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff
};
static const guint8 wavpack_header[4] = { 'w', 'v', 'p', 'k' };
static const guint8 wavpack_header_mask[4] = { 0xff, 0xff, 0xff, 0xff };
static const guint8 mpc7_header[4] = { 'M', 'P', '+', 0x07 };
static const guint8 mpc71_header[4] = { 'M', 'P', '+', 0x17 };
static const guint8 mpc7_mask[4] = { 0xff, 0xff, 0xff, 0xff };
static const guint8 mpc8_header[4] = { 'M', 'P', 'C', 'K' };
static const guint8 mpc8_mask[4] = { 0xff, 0xff, 0xff, 0xff };
static const guint8 ac3_sync[2] = { 0x0b, 0x77 };
static const guint8 ac3_sync_mask[2] = { 0xff, 0xff };
static const guint8 ape_header[4] = { 'M', 'A', 'C', ' ' };
static const guint8 ape_header_mask[4] = { 0xff, 0xff, 0xff, 0xff };
static const guint8 asf_header[16] = {
	0x30, 0x26, 0xb2, 0x75, 0x8e, 0x66, 0xcf, 0x11,
	0xa6, 0xd9, 0x00, 0xaa, 0x00, 0x62, 0xce, 0x6c
};
static const guint8 asf_header_mask[16] = {
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff,
	0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff
};

const FfAudioContainerPolicy ffaudio_containers[] = {
	{
		.demuxer = FFAUDIO_DEMUXER_WAV,
		.header = wav_header,
		.header_mask = wav_header_mask,
		.header_size = sizeof wav_header,
		.probe_limit = FFAUDIO_WAV_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_FLAC,
		.header = flac_header,
		.header_mask = flac_header_mask,
		.header_size = sizeof flac_header,
		.probe_limit = FFAUDIO_FLAC_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MP3,
		.header = mp3_frame_header1,
		.header_mask = mp3_frame_mask,
		.header_size = sizeof mp3_frame_header1,
		.probe_limit = FFAUDIO_MP3_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MP3,
		.header = mp3_frame_header2,
		.header_mask = mp3_frame_mask,
		.header_size = sizeof mp3_frame_header2,
		.probe_limit = FFAUDIO_MP3_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MP3,
		.header = mp3_frame_header3,
		.header_mask = mp3_frame_mask,
		.header_size = sizeof mp3_frame_header3,
		.probe_limit = FFAUDIO_MP3_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_AAC,
		.header = adts_header,
		.header_mask = adts_mask,
		.header_size = sizeof adts_header,
		.probe_limit = FFAUDIO_ADTS_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = FALSE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_AAC,
		.header = id3_header,
		.header_mask = id3_mask,
		.header_size = sizeof id3_header,
		.probe_limit = FFAUDIO_ADTS_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = FALSE,
		.check = FFAUDIO_CHECK_ID3_ADTS,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MP3,
		.header = id3_header,
		.header_mask = id3_mask,
		.header_size = sizeof id3_header,
		.probe_limit = FFAUDIO_MP3_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_OGG,
		.header = ogg_header,
		.header_mask = ogg_header_mask,
		.header_size = sizeof ogg_header,
		.probe_limit = FFAUDIO_OGG_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_AIFF,
		.header = aiff_header,
		.header_mask = form_header_mask,
		.header_size = sizeof aiff_header,
		.probe_limit = FFAUDIO_AIFF_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_AIFF,
		.header = aifc_header,
		.header_mask = form_header_mask,
		.header_size = sizeof aifc_header,
		.probe_limit = FFAUDIO_AIFF_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_WAVPACK,
		.header = wavpack_header,
		.header_mask = wavpack_header_mask,
		.header_size = sizeof wavpack_header,
		.probe_limit = FFAUDIO_WAVPACK_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MPC,
		.header = mpc7_header,
		.header_mask = mpc7_mask,
		.header_size = sizeof mpc7_header,
		.probe_limit = FFAUDIO_MPC_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MPC,
		.header = mpc71_header,
		.header_mask = mpc7_mask,
		.header_size = sizeof mpc71_header,
		.probe_limit = FFAUDIO_MPC_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MPC8,
		.header = mpc8_header,
		.header_mask = mpc8_mask,
		.header_size = sizeof mpc8_header,
		.probe_limit = FFAUDIO_MPC_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = TRUE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_AC3,
		.header = ac3_sync,
		.header_mask = ac3_sync_mask,
		.header_size = sizeof ac3_sync,
		.probe_limit = FFAUDIO_AC3_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = FALSE,
		.check = FFAUDIO_CHECK_AC3,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_EAC3,
		.header = ac3_sync,
		.header_mask = ac3_sync_mask,
		.header_size = sizeof ac3_sync,
		.probe_limit = FFAUDIO_AC3_PROBE_LIMIT,
		.bounded = TRUE,
		.header_duration = FALSE,
		.check = FFAUDIO_CHECK_EAC3,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_APE, .header = ape_header,
		.header_mask = ape_header_mask, .header_size = sizeof ape_header,
		.probe_limit = FFAUDIO_APE_PROBE_LIMIT, .bounded = TRUE,
		.header_duration = TRUE, .check = FFAUDIO_CHECK_APE,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_ASF, .header = asf_header,
		.header_mask = asf_header_mask, .header_size = sizeof asf_header,
		.probe_limit = FFAUDIO_ASF_PROBE_LIMIT, .bounded = TRUE,
		.header_duration = TRUE, .check = FFAUDIO_CHECK_ASF,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MOV,
		.header = mp4_m4a,
		.header_mask = mp4_mask,
		.header_size = sizeof mp4_m4a,
		.bounded = FALSE,
		.header_duration = TRUE,
		.check = FFAUDIO_CHECK_MP4,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MOV,
		.header = mp4_m4b,
		.header_mask = mp4_mask,
		.header_size = sizeof mp4_m4b,
		.bounded = FALSE,
		.header_duration = TRUE,
		.check = FFAUDIO_CHECK_MP4,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MOV,
		.header = mp4_m4v,
		.header_mask = mp4_mask,
		.header_size = sizeof mp4_m4v,
		.bounded = FALSE,
		.header_duration = TRUE,
		.check = FFAUDIO_CHECK_MP4,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MOV,
		.header = mp4_mp41,
		.header_mask = mp4_mask,
		.header_size = sizeof mp4_mp41,
		.bounded = FALSE,
		.header_duration = TRUE,
		.check = FFAUDIO_CHECK_MP4,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MOV,
		.header = mp4_mp42,
		.header_mask = mp4_mask,
		.header_size = sizeof mp4_mp42,
		.bounded = FALSE,
		.header_duration = TRUE,
		.check = FFAUDIO_CHECK_MP4,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MOV,
		.header = mp4_isom,
		.header_mask = mp4_mask,
		.header_size = sizeof mp4_isom,
		.bounded = FALSE,
		.header_duration = TRUE,
		.check = FFAUDIO_CHECK_MP4,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MOV,
		.header = mp4_dash,
		.header_mask = mp4_mask,
		.header_size = sizeof mp4_dash,
		.bounded = FALSE,
		.header_duration = TRUE,
		.check = FFAUDIO_CHECK_MP4,
	},
	{
		.demuxer = FFAUDIO_DEMUXER_MOV,
		.header = mp4_iso,
		.header_mask = mp4_iso_mask,
		.header_size = sizeof mp4_iso,
		.bounded = FALSE,
		.header_duration = TRUE,
		.check = FFAUDIO_CHECK_MP4,
	},
	{ NULL, NULL, NULL, 0, 0, FALSE, FALSE, FFAUDIO_CHECK_NONE },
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
	{ FFAUDIO_DEMUXER_WAV, AV_CODEC_ID_MP2, 2 },
	{ FFAUDIO_DEMUXER_WAV, AV_CODEC_ID_MP3, 2 },
	{ FFAUDIO_DEMUXER_FLAC, AV_CODEC_ID_FLAC, 2 },
	{ FFAUDIO_DEMUXER_MP3, AV_CODEC_ID_MP3, 2 },
	{ FFAUDIO_DEMUXER_MP3, AV_CODEC_ID_MP2, 2 },
	{ FFAUDIO_DEMUXER_MP3, AV_CODEC_ID_MP1, 2 },
	{ FFAUDIO_DEMUXER_AIFF, AV_CODEC_ID_PCM_S8, 2 },
	{ FFAUDIO_DEMUXER_AIFF, AV_CODEC_ID_PCM_S16BE, 2 },
	{ FFAUDIO_DEMUXER_AIFF, AV_CODEC_ID_PCM_S24BE, 2 },
	{ FFAUDIO_DEMUXER_AIFF, AV_CODEC_ID_PCM_S32BE, 2 },
	{ FFAUDIO_DEMUXER_AIFF, AV_CODEC_ID_PCM_F32BE, 2 },
	{ FFAUDIO_DEMUXER_AIFF, AV_CODEC_ID_PCM_F64BE, 2 },
	{ FFAUDIO_DEMUXER_AIFF, AV_CODEC_ID_PCM_ALAW, 2 },
	{ FFAUDIO_DEMUXER_AIFF, AV_CODEC_ID_PCM_MULAW, 2 },
	{ FFAUDIO_DEMUXER_WAVPACK, AV_CODEC_ID_WAVPACK, 2 },
	{ FFAUDIO_DEMUXER_MPC, AV_CODEC_ID_MUSEPACK7, 2 },
	{ FFAUDIO_DEMUXER_MPC8, AV_CODEC_ID_MUSEPACK8, 2 },
	{ FFAUDIO_DEMUXER_AC3, AV_CODEC_ID_AC3, 2 },
	{ FFAUDIO_DEMUXER_EAC3, AV_CODEC_ID_EAC3, 2 },
	{ FFAUDIO_DEMUXER_APE, AV_CODEC_ID_APE, 2 },
	{ FFAUDIO_DEMUXER_OGG, AV_CODEC_ID_VORBIS, 2 },
	{ FFAUDIO_DEMUXER_OGG, AV_CODEC_ID_OPUS, 2 },
	{ FFAUDIO_DEMUXER_ASF, AV_CODEC_ID_WMAV1, 2 },
	{ FFAUDIO_DEMUXER_ASF, AV_CODEC_ID_WMAV2, 2 },
	{ FFAUDIO_DEMUXER_MOV, AV_CODEC_ID_AAC, 2 },
	{ FFAUDIO_DEMUXER_MOV, AV_CODEC_ID_ALAC, 2 },
	{ FFAUDIO_DEMUXER_AAC, AV_CODEC_ID_AAC, 2 },
	{ NULL, AV_CODEC_ID_NONE, 0 },
};

const guint ffaudio_format_count = G_N_ELEMENTS(ffaudio_formats) - 1;

static gboolean adts_match(const guint8 *header, gsize length)
{
	if (length < 7 || header[0] != 0xff || (header[1] & 0xf6) != 0xf0 ||
	    ((header[2] >> 2) & 15) >= 13)
		return FALSE;
	gsize frame_size = (AV_RB24(header + 3) >> 5) & 0x1fff;

	return frame_size > ((header[1] & 1) ? 7 : 9);
}

static gboolean id3_adts_match(AVIOContext *io, const guint8 *header)
{
	gint64 length = 0;
	guint8 frame[7];

	if (memcmp(header, "ID3", 3) != 0)
		return FALSE;
	for (int i = 6; i < 10; i++)
	{
		if (header[i] & 0x80)
			return FALSE;
		length = length * 128 + header[i];
	}
	if (length > 32 * 1024)
		return FALSE;
	gint64 skip = 10 + length + ((header[5] & 0x10) ? 10 : 0);

	if (avio_seek(io, skip, SEEK_SET) < 0 ||
	    avio_read(io, frame, sizeof frame) != sizeof frame)
		return FALSE;
	return adts_match(frame, sizeof frame);
}

static gboolean ac3_codec_match(const guint8 *header, gboolean eac3)
{
	guint bsid = header[5] >> 3;

	if (eac3)
		return bsid >= 16;
	return bsid > 0 && bsid <= 10;
}

static const AVInputFormat *ffaudio_identify(AVIOContext *io, gboolean *bounded,
					     gint64 *probe_limit)
{
	guint8 header[16];
	int got = avio_read(io, header, sizeof header);

	if (got < 12)
		return NULL;
	for (guint i = 0; i < ffaudio_container_count; i++)
	{
		const FfAudioContainerPolicy *container = &ffaudio_containers[i];
		gboolean matches = TRUE;

		if (container->header_size > (gsize) got)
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
		if (container->check == FFAUDIO_CHECK_MP4 &&
		    AV_RB32(header) < 16)
			continue;
		if (container->check == FFAUDIO_CHECK_ID3_ADTS &&
		    !id3_adts_match(io, header))
			continue;
		if (container->check == FFAUDIO_CHECK_AC3 &&
		    !ac3_codec_match(header, FALSE))
			continue;
		if (container->check == FFAUDIO_CHECK_EAC3 &&
		    !ac3_codec_match(header, TRUE))
			continue;
		if (container->check == FFAUDIO_CHECK_APE &&
		    !ff_ape_header_supported(io, header))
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

static gboolean ffaudio_validate(AVIOContext *io, const AVInputFormat *format)
{
	if (format == av_find_input_format("mov"))
		return ff_validate_mp4_boxes(io);
	if (format == av_find_input_format("asf"))
		return ff_validate_asf_header(io);
	return TRUE;
}

static gboolean ffaudio_header_duration(const AVInputFormat *format)
{
	for (guint i = 0; i < ffaudio_container_count; i++)
	{
		const FfAudioContainerPolicy *container = &ffaudio_containers[i];

		if (av_find_input_format(container->demuxer) == format)
			return container->header_duration;
	}
	return FALSE;
}

const FfPolicy ffaudio_policy = {
	.formats = ffaudio_formats,
	.identify = ffaudio_identify,
	.validate = ffaudio_validate,
	.duration_from_header = ffaudio_header_duration,
};
