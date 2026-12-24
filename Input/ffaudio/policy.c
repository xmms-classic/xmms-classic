#include "policy.h"

static gboolean ffaudio_accepts(const AVInputFormat *format, enum AVCodecID codec)
{
	if (format == av_find_input_format("flac"))
		return codec == AV_CODEC_ID_FLAC;
	if (format != av_find_input_format("wav"))
		return FALSE;
	switch (codec)
	{
	case AV_CODEC_ID_PCM_S8:
	case AV_CODEC_ID_PCM_U8:
	case AV_CODEC_ID_PCM_S16LE:
	case AV_CODEC_ID_PCM_S16BE:
	case AV_CODEC_ID_PCM_S24LE:
	case AV_CODEC_ID_PCM_S24BE:
	case AV_CODEC_ID_PCM_S32LE:
	case AV_CODEC_ID_PCM_S32BE:
	case AV_CODEC_ID_PCM_F32LE:
	case AV_CODEC_ID_PCM_F32BE:
	case AV_CODEC_ID_PCM_F64LE:
	case AV_CODEC_ID_PCM_F64BE:
	case AV_CODEC_ID_PCM_ALAW:
	case AV_CODEC_ID_PCM_MULAW:
		return TRUE;
	default:
		return FALSE;
	}
}

static const AVInputFormat *ffaudio_identify(AVIOContext *io, gboolean *bounded)
{
	guint8 header[12];

	if (avio_read(io, header, sizeof header) != sizeof header)
		return NULL;
	if (!memcmp(header, "RIFF", 4) && !memcmp(header + 8, "WAVE", 4))
	{
		*bounded = TRUE;
		return av_find_input_format("wav");
	}
	if (!memcmp(header, "fLaC", 4) && (header[4] & 0x7f) == 0 &&
	    header[5] == 0 && header[6] == 0 && header[7] == 34)
	{
		*bounded = TRUE;
		return av_find_input_format("flac");
	}
	return NULL;
}

const FfPolicy ffaudio_policy = {
	.demuxers = "wav,flac",
	.identify = ffaudio_identify,
	.accepts = ffaudio_accepts,
	.duration_from_header = TRUE,
};
