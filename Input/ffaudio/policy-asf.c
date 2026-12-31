#include "policy.h"

#include <libavutil/intreadwrite.h>
#include <string.h>

static const guint8 asf_header_guid[16] = {
	0x30, 0x26, 0xb2, 0x75, 0x8e, 0x66, 0xcf, 0x11,
	0xa6, 0xd9, 0x00, 0xaa, 0x00, 0x62, 0xce, 0x6c
};
static const guint8 asf_encryption_guids[][16] = {
	{
		0xfb, 0xb3, 0x11, 0x22, 0x23, 0xbd, 0xd2, 0x11,
		0xb4, 0xb7, 0x00, 0xa0, 0xc9, 0x55, 0xfc, 0x6e
	},
	{
		0x14, 0xe6, 0x8a, 0x29, 0x22, 0x26, 0x17, 0x4c,
		0xb9, 0x35, 0xda, 0xe0, 0x7e, 0xe9, 0x28, 0x9c
	},
	{
		0x7b, 0x85, 0x05, 0x43, 0xb3, 0xd3, 0xd2, 0x11,
		0xb4, 0xb7, 0x00, 0xa0, 0xc9, 0x55, 0xfc, 0x6e
	}
};

gboolean ff_validate_asf_header(AVIOContext *io)
{
	guint8 header[30];

	if (avio_seek(io, 0, SEEK_SET) != 0 ||
	    avio_read(io, header, sizeof header) != (int) sizeof header ||
	    memcmp(header, asf_header_guid, sizeof asf_header_guid) != 0)
		return FALSE;
	guint64 header_size = AV_RL64(header + 16);
	guint32 count = AV_RL32(header + 24);
	gint64 file_size = avio_size(io);

	if (header_size < sizeof header || header_size > FFAUDIO_ASF_PROBE_LIMIT ||
	    count == 0 || count > 1024 ||
	    (file_size > 0 && header_size > (guint64) file_size))
		return FALSE;
	guint64 remaining = header_size - sizeof header;

	for (guint32 i = 0; i < count; i++)
	{
		guint8 object[24];

		if (remaining < sizeof object ||
		    avio_read(io, object, sizeof object) != (int) sizeof object)
			return FALSE;
		guint64 size = AV_RL64(object + 16);

		if (size < sizeof object || size > remaining)
			return FALSE;
		for (gsize j = 0; j < G_N_ELEMENTS(asf_encryption_guids); j++)
			if (memcmp(object, asf_encryption_guids[j], 16) == 0)
				return FALSE;
		if (size > sizeof object && avio_skip(io, size - sizeof object) < 0)
			return FALSE;
		remaining -= size;
	}
	return remaining == 0;
}
