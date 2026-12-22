#include "policy.h"

static gboolean aac_accepts(const AVInputFormat *format, enum AVCodecID codec)
{
	if (format == av_find_input_format("aac"))
		return codec == AV_CODEC_ID_AAC;
	return format == av_find_input_format("mov") &&
		(codec == AV_CODEC_ID_AAC || codec == AV_CODEC_ID_ALAC);
}

const FfPolicy aac_policy = {
	.demuxers = "mov,aac",
	.accepts = aac_accepts,
};
