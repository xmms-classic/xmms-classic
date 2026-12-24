#include "policy.h"

#include <libavutil/intreadwrite.h>

static gboolean aac_accepts(const AVInputFormat *format, enum AVCodecID codec)
{
	if (format == av_find_input_format("aac"))
		return codec == AV_CODEC_ID_AAC;
	return format == av_find_input_format("mov") &&
		(codec == AV_CODEC_ID_AAC || codec == AV_CODEC_ID_ALAC);
}

static gboolean mp4_brand(guint32 brand)
{
	switch (brand) {
	case MKBETAG('M', '4', 'A', ' '):
	case MKBETAG('M', '4', 'B', ' '):
	case MKBETAG('M', '4', 'V', ' '):
	case MKBETAG('m', 'p', '4', '1'):
	case MKBETAG('m', 'p', '4', '2'):
	case MKBETAG('i', 's', 'o', 'm'):
	case MKBETAG('d', 'a', 's', 'h'):
		return TRUE;
	default:
		return (brand >> 8) == (MKBETAG('i', 's', 'o', 0) >> 8) &&
			g_ascii_isdigit(brand & 255);
	}
}

static const AVInputFormat *aac_identify(AVIOContext *io, gboolean *bounded,
					 gint64 *probe_limit)
{
	(void) probe_limit;
	guint8 header[10];

	if (avio_read(io, header, sizeof header) != sizeof header)
		return NULL;
	if (!memcmp(header + 4, "ftyp", 4)) {
		if (AV_RB32(header) < 16 || avio_seek(io, 8, SEEK_SET) < 0 ||
		    !mp4_brand(avio_rb32(io)))
			return NULL;
		*bounded = FALSE;
		return av_find_input_format("mov");
	}
	if (!memcmp(header, "ID3", 3)) {
		int length = 0;

		for (int i = 6; i < 10; i++) {
			if (header[i] & 128)
				return NULL;
			length = length * 128 + header[i];
		}
		if (length > 32 * 1024 ||
		    avio_skip(io, length + ((header[5] & 16) ? 10 : 0)) < 0 ||
		    avio_read(io, header, 7) != 7)
			return NULL;
	}
	int frame_size = (AV_RB24(header + 3) >> 5) & 0x1fff;

	if (header[0] != 255 || (header[1] & 0xf6) != 0xf0 ||
	    ((header[2] >> 2) & 15) >= 13 || frame_size <= ((header[1] & 1) ? 7 : 9))
		return NULL;
	return av_find_input_format("aac");
}

static gboolean aac_validate(AVIOContext *io, const AVInputFormat *format)
{
	if (format != av_find_input_format("mov"))
		return TRUE;
	return ff_validate_mp4_boxes(io);
}

const FfPolicy aac_policy = {
	.demuxers = "mov,aac",
	.identify = aac_identify,
	.validate = aac_validate,
	.accepts = aac_accepts,
};
