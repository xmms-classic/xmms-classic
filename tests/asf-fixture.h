#ifndef XMMS_TEST_ASF_FIXTURE_H
#define XMMS_TEST_ASF_FIXTURE_H

#include <glib.h>
#include <string.h>

static const guint8 asf_header_guid[16] = {
	0x30, 0x26, 0xb2, 0x75, 0x8e, 0x66, 0xcf, 0x11,
	0xa6, 0xd9, 0x00, 0xaa, 0x00, 0x62, 0xce, 0x6c
};
static const guint8 asf_file_properties_guid[16] = {
	0xa1, 0xdc, 0xab, 0x8c, 0x47, 0xa9, 0xcf, 0x11,
	0x8e, 0xe4, 0x00, 0xc0, 0x0c, 0x20, 0x53, 0x65
};
static const guint8 asf_stream_properties_guid[16] = {
	0x91, 0x07, 0xdc, 0xb7, 0xb7, 0xa9, 0xcf, 0x11,
	0x8e, 0xe6, 0x00, 0xc0, 0x0c, 0x20, 0x53, 0x65
};
static const guint8 asf_metadata_library_guid[16] = {
	0x94, 0x1c, 0x23, 0x44, 0x98, 0x94, 0xd1, 0x49,
	0xa1, 0x41, 0x1d, 0x13, 0x4e, 0x45, 0x70, 0x54
};
static const guint8 asf_content_encryption_guid[16] = {
	0xfb, 0xb3, 0x11, 0x22, 0x23, 0xbd, 0xd2, 0x11,
	0xb4, 0xb7, 0x00, 0xa0, 0xc9, 0x55, 0xfc, 0x6e
};
static const guint8 asf_extended_encryption_guid[16] = {
	0x14, 0xe6, 0x8a, 0x29, 0x22, 0x26, 0x17, 0x4c,
	0xb9, 0x35, 0xda, 0xe0, 0x7e, 0xe9, 0x28, 0x9c
};

static guint32 asf_le32(const guint8 *p)
{
	return (guint32) p[0] | (guint32) p[1] << 8 |
		(guint32) p[2] << 16 | (guint32) p[3] << 24;
}

static guint64 asf_le64(const guint8 *p)
{
	return (guint64) asf_le32(p) | (guint64) asf_le32(p + 4) << 32;
}

static void asf_put_le32(guint8 *p, guint32 value)
{
	p[0] = value & 0xff;
	p[1] = (value >> 8) & 0xff;
	p[2] = (value >> 16) & 0xff;
	p[3] = (value >> 24) & 0xff;
}

static void asf_put_le64(guint8 *p, guint64 value)
{
	asf_put_le32(p, value & 0xffffffffu);
	asf_put_le32(p + 4, value >> 32);
}

static gboolean asf_find_object(const guint8 *data, gsize length,
				const guint8 guid[16], gsize *offset,
				gsize *size)
{
	g_assert_cmpuint(length, >=, 30);
	g_assert_cmpmem(data, 16, asf_header_guid, 16);
	guint64 header_size = asf_le64(data + 16);
	guint32 count = asf_le32(data + 24);

	g_assert_cmpuint(header_size, >=, 30);
	g_assert_cmpuint(header_size, <=, length);
	gsize pos = 30;

	for (guint32 i = 0; i < count; i++)
	{
		g_assert_cmpuint(pos + 24, <=, header_size);
		guint64 object_size = asf_le64(data + pos + 16);

		g_assert_cmpuint(object_size, >=, 24);
		g_assert_cmpuint(pos + object_size, <=, header_size);
		if (!memcmp(data + pos, guid, 16))
		{
			if (offset)
				*offset = pos;
			if (size)
				*size = object_size;
			return TRUE;
		}
		pos += object_size;
	}
	g_assert_cmpuint(pos, ==, header_size);
	return FALSE;
}

static GByteArray *asf_insert_object(const guint8 *data, gsize length,
				     const guint8 guid[16],
				     const guint8 *payload,
				     gsize payload_length)
{
	g_assert_cmpuint(length, >=, 30);
	g_assert_cmpmem(data, 16, asf_header_guid, 16);
	guint64 header_size = asf_le64(data + 16);
	guint32 count = asf_le32(data + 24);

	g_assert_cmpuint(header_size, >=, 30);
	g_assert_cmpuint(header_size, <=, length);
	GByteArray *object = g_byte_array_new();
	guint8 header[24];
	guint64 object_size = 24 + payload_length;

	asf_put_le64(header + 16, object_size);
	memcpy(header, guid, 16);
	g_byte_array_append(object, header, sizeof header);
	g_byte_array_append(object, payload, payload_length);
	GByteArray *out = g_byte_array_sized_new(length + object->len);

	g_byte_array_append(out, data, 30);
	g_byte_array_append(out, object->data, object->len);
	g_byte_array_append(out, data + 30, length - 30);
	asf_put_le64(out->data + 16, header_size + object->len);
	asf_put_le32(out->data + 24, count + 1);
	g_byte_array_unref(object);
	return out;
}

#endif
