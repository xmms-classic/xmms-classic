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

/* MOV may replace an encrypted sample entry with its original codec tag. */
static gboolean clear_boxes(AVIOContext *io, gint64 end, unsigned depth)
{
	gboolean seen_mdat = FALSE;

	while (avio_tell(io) < end) {
		gint64 start = avio_tell(io);
		guint64 size = avio_rb32(io);
		guint32 type = avio_rb32(io);

		if (size == 1)
			size = avio_rb64(io);
		else if (!size)
			size = end - start;
		if (avio_feof(io) || size < (guint64)(avio_tell(io) - start) ||
		    size > (guint64)(end - start)) {
			/* Some encoders leave unreferenced bytes after mdat. */
			if (depth == 0 && seen_mdat)
				return TRUE;
			return FALSE;
		}
		if (depth == 0 && type == MKBETAG('m', 'd', 'a', 't'))
			seen_mdat = TRUE;
		gint64 next = start + size;

		switch (type) {
		case MKBETAG('e', 'n', 'c', 'a'):
		case MKBETAG('d', 'r', 'm', 's'):
		case MKBETAG('p', 's', 's', 'h'):
		case MKBETAG('s', 'e', 'n', 'c'):
			return FALSE;
		case MKBETAG('s', 't', 's', 'd'):
			if (avio_skip(io, 8) < 0 || avio_tell(io) > next)
				return FALSE;
			G_GNUC_FALLTHROUGH;
		case MKBETAG('m', 'o', 'o', 'v'):
		case MKBETAG('t', 'r', 'a', 'k'):
		case MKBETAG('m', 'd', 'i', 'a'):
		case MKBETAG('m', 'i', 'n', 'f'):
		case MKBETAG('s', 't', 'b', 'l'):
			if (depth >= 6 || !clear_boxes(io, next, depth + 1))
				return FALSE;
			break;
		default:
			if (avio_seek(io, next, SEEK_SET) < 0)
				return FALSE;
		}
	}
	return TRUE;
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
	gint64 size = avio_size(io);

	return size > 0 && avio_seek(io, 0, SEEK_SET) == 0 && clear_boxes(io, size, 0);
}

const FfPolicy aac_policy = {
	.demuxers = "mov,aac",
	.identify = aac_identify,
	.validate = aac_validate,
	.accepts = aac_accepts,
};
