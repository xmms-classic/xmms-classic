#ifndef XMMS_TEST_TAG_DUPLICATE_FIXTURE_H
#define XMMS_TEST_TAG_DUPLICATE_FIXTURE_H

#include <glib.h>
#include <string.h>

#include "tag-fixture.h"

typedef struct
{
	gsize pos;
	gsize size;
} TagBox;

static TagBox tag_find_box(const guint8 *data, gsize start, gsize end,
			   const char *type)
{
	gsize pos = start;

	while (pos + 8 <= end)
	{
		gsize size = tag_fixture_be32(data + pos);

		if (size < 8 || pos + size > end)
			g_assert_not_reached();
		if (!memcmp(data + pos + 4, type, 4))
			return (TagBox) { pos, size };
		pos += size;
	}
	g_assert_not_reached();
	return (TagBox) { 0, 0 };
}

/* Byte-level MP4 edit: duplicate one ilst entry and swap its text value,
 * then grow the moov, udta, meta and ilst ancestor sizes. */
static gchar *tag_duplicate_mp4_item(const gchar *dir, const gchar *source,
				     const gchar *name, const char *item_type,
				     const char *old_value,
				     const char *new_value)
{
	g_autofree gchar *data = NULL;
	gsize length = 0;
	gboolean ok = g_file_get_contents(source, &data, &length, NULL);

	g_assert_true(ok);
	TagBox moov = tag_find_box((const guint8 *) data, 0, length, "moov");
	TagBox udta = tag_find_box((const guint8 *) data, moov.pos + 8,
				   moov.pos + moov.size, "udta");
	TagBox meta = tag_find_box((const guint8 *) data, udta.pos + 8,
				   udta.pos + udta.size, "meta");
	TagBox ilst = tag_find_box((const guint8 *) data, meta.pos + 12,
				   meta.pos + meta.size, "ilst");
	TagBox item = tag_find_box((const guint8 *) data, ilst.pos + 8,
				   ilst.pos + ilst.size, item_type);
	gsize old_len = strlen(old_value);

	g_assert_cmpuint(old_len, ==, strlen(new_value));
	GByteArray *copy = g_byte_array_new();

	g_byte_array_append(copy, (const guint8 *) data + item.pos, item.size);
	gboolean patched = FALSE;

	for (gsize i = 0; i + old_len <= copy->len && !patched; i++)
		if (!memcmp(copy->data + i, old_value, old_len))
		{
			memcpy(copy->data + i, new_value, old_len);
			patched = TRUE;
		}
	g_assert_true(patched);
	gsize insert_at = item.pos + item.size;
	GByteArray *out = g_byte_array_new();

	g_byte_array_append(out, (const guint8 *) data, insert_at);
	g_byte_array_append(out, copy->data, copy->len);
	g_byte_array_append(out, (const guint8 *) data + insert_at,
			    length - insert_at);
	gsize delta = copy->len;
	const gsize ancestors[] = { moov.pos, udta.pos, meta.pos, ilst.pos };

	for (gsize i = 0; i < G_N_ELEMENTS(ancestors); i++)
		tag_fixture_put_be32(out->data + ancestors[i],
			     tag_fixture_be32(out->data + ancestors[i]) + delta);
	gchar *path = g_build_filename(dir, name, NULL);

	ok = g_file_set_contents(path, (const gchar *) out->data, out->len,
				 NULL);
	g_assert_true(ok);
	g_byte_array_free(out, TRUE);
	g_byte_array_free(copy, TRUE);
	return path;
}

/* Byte-level ASF edit: duplicate the extended content description object
 * with its UTF-16 value swapped, then grow the header size and count. */
static gchar *tag_duplicate_asf_descriptor(const gchar *dir,
					   const gchar *source,
					   const gchar *name,
					   const char *old_value,
					   const char *new_value)
{
	static const guint8 asf_header[] = {
		0x30, 0x26, 0xb2, 0x75, 0x8e, 0x66, 0xcf, 0x11,
		0xa6, 0xd9, 0x00, 0xaa, 0x00, 0x62, 0xce, 0x6c
	};
	static const guint8 asf_ext_content[] = {
		0x40, 0xa4, 0xd0, 0xd2, 0x07, 0xe3, 0xd2, 0x11,
		0x97, 0xf0, 0x00, 0xa0, 0xc9, 0x5e, 0xa8, 0x50
	};
	g_autofree gchar *data = NULL;
	gsize length = 0;
	gboolean ok = g_file_get_contents(source, &data, &length, NULL);

	g_assert_true(ok);
	g_assert_true(length >= 30);
	g_assert_true(!memcmp(data, asf_header, sizeof asf_header));
	gsize hdr_size = tag_fixture_le64((const guint8 *) data + 16);

	g_assert_true(length >= hdr_size);
	gsize pos = 30;
	gsize obj_size = 0;

	while (pos + 24 <= hdr_size)
	{
		obj_size = tag_fixture_le64((const guint8 *) data + pos + 16);
		g_assert_true(obj_size >= 24 && pos + obj_size <= hdr_size);
		if (!memcmp(data + pos, asf_ext_content,
			    sizeof asf_ext_content))
			break;
		pos += obj_size;
	}
	g_assert_true(pos + 24 <= hdr_size);
	GByteArray *copy = g_byte_array_new();

	g_byte_array_append(copy, (const guint8 *) data + pos, obj_size);
	GByteArray *old_utf16 = g_byte_array_new();
	GByteArray *new_utf16 = g_byte_array_new();

	for (gsize i = 0; i < strlen(old_value); i++)
		tag_fixture_put_le16(old_utf16, (guint16) old_value[i]);
	for (gsize i = 0; i < strlen(new_value); i++)
		tag_fixture_put_le16(new_utf16, (guint16) new_value[i]);
	g_assert_cmpuint(old_utf16->len, ==, new_utf16->len);
	gboolean patched = FALSE;

	for (gsize i = 0; i + old_utf16->len <= copy->len && !patched; i++)
		if (!memcmp(copy->data + i, old_utf16->data, old_utf16->len))
		{
			memcpy(copy->data + i, new_utf16->data, new_utf16->len);
			patched = TRUE;
		}
	g_assert_true(patched);
	g_byte_array_free(old_utf16, TRUE);
	g_byte_array_free(new_utf16, TRUE);
	GByteArray *out = g_byte_array_new();

	g_byte_array_append(out, (const guint8 *) data, pos + obj_size);
	g_byte_array_append(out, copy->data, copy->len);
	g_byte_array_append(out, (const guint8 *) data + pos + obj_size,
			    length - pos - obj_size);
	guint32 count = tag_fixture_le32(out->data + 24);

	tag_fixture_put_le32_at(out->data + 24, count + 1);
	tag_fixture_put_le64(out->data + 16, hdr_size + obj_size);
	gchar *path = g_build_filename(dir, name, NULL);

	ok = g_file_set_contents(path, (const gchar *) out->data, out->len,
				 NULL);
	g_assert_true(ok);
	g_byte_array_free(out, TRUE);
	g_byte_array_free(copy, TRUE);
	return path;
}

#endif
