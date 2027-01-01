#include "policy.h"

#include <libavutil/intreadwrite.h>

static gboolean ape_bits_supported(guint bps)
{
	return bps == 8 || bps == 16 || bps == 24;
}

static gboolean ape_compression_supported(guint version, guint compression)
{
	if (!compression || compression > 5000 || compression % 1000)
		return FALSE;
	return version >= 3930 || compression != 5000;
}

static gboolean ape_new_header_supported(AVIOContext *io, guint version)
{
	guint8 descriptor[44], header[24];

	if (avio_seek(io, 8, SEEK_SET) != 8 ||
	    avio_read(io, descriptor, sizeof descriptor) != sizeof descriptor)
		return FALSE;
	guint32 descriptor_length = AV_RL32(descriptor);
	guint32 header_length = AV_RL32(descriptor + 4);
	guint32 seektable_length = AV_RL32(descriptor + 8);

	if (descriptor_length < 52 || header_length < 24 ||
	    seektable_length < 4)
		return FALSE;
	gint64 position = descriptor_length;

	if (avio_seek(io, position, SEEK_SET) != position ||
	    avio_read(io, header, sizeof header) != sizeof header)
		return FALSE;
	guint compression = AV_RL16(header);
	guint32 blocks = AV_RL32(header + 4);
	guint32 final = AV_RL32(header + 8);
	guint32 total = AV_RL32(header + 12);
	guint bps = AV_RL16(header + 16);
	guint channels = AV_RL16(header + 18);
	guint32 rate = AV_RL32(header + 20);

	if (!ape_compression_supported(version, compression) || !blocks ||
	    !final || final > blocks || !total ||
	    (gint64) seektable_length / 4 < total ||
	    !ape_bits_supported(bps) || channels < 1 || channels > 2 || !rate)
		return FALSE;
	return TRUE;
}

static gboolean ape_old_header_supported(AVIOContext *io)
{
	guint8 header[32];

	if (avio_seek(io, 0, SEEK_SET) != 0 ||
	    avio_read(io, header, sizeof header) != sizeof header)
		return FALSE;
	guint version = AV_RL16(header + 4);
	guint compression = AV_RL16(header + 6);
	guint flags = AV_RL16(header + 8);
	guint channels = AV_RL16(header + 10);
	guint32 rate = AV_RL32(header + 12);
	guint32 total = AV_RL32(header + 24);
	guint32 final = AV_RL32(header + 28);
	guint bps = (flags & 1) ? 8 : ((flags & 8) ? 24 : 16);
	guint blocks = version >= 3950 ? 73728 * 4 :
		((version >= 3900 || (version >= 3800 && compression >= 4000)) ?
		 73728 : 9216);

	if (!ape_compression_supported(version, compression) || !total ||
	    !final || final > blocks || !ape_bits_supported(bps) ||
	    channels < 1 || channels > 2 || !rate)
		return FALSE;
	return TRUE;
}

gboolean ff_ape_header_supported(AVIOContext *io, const guint8 *header)
{
	guint version = AV_RL16(header + 4);

	if (version < 3800 || version > 3990)
		return FALSE;
	return version >= 3980 ? ape_new_header_supported(io, version) :
		ape_old_header_supported(io);
}
