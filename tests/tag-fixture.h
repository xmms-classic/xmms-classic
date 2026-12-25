#ifndef XMMS_TEST_TAG_FIXTURE_H
#define XMMS_TEST_TAG_FIXTURE_H

#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>

static void tag_fixture_put_le16(GByteArray *out, guint16 value)
{
	g_byte_array_append(out,
		(const guint8[]){ value & 0xff, value >> 8 }, 2);
}

static void tag_fixture_put_le32(GByteArray *out, guint32 value)
{
	g_byte_array_append(out, (const guint8[]){ value & 0xff,
		(value >> 8) & 0xff, (value >> 16) & 0xff, value >> 24 }, 4);
}

static guint32 tag_fixture_le32(const guint8 *p)
{
	return p[0] | ((guint32) p[1] << 8) | ((guint32) p[2] << 16) |
	       ((guint32) p[3] << 24);
}

static guint32 tag_fixture_be32(const guint8 *p)
{
	return (guint32) p[0] << 24 | (guint32) p[1] << 16 |
	       (guint32) p[2] << 8 | p[3];
}

static void tag_fixture_put_be32(guint8 *p, guint32 value)
{
	p[0] = value >> 24;
	p[1] = (value >> 16) & 0xff;
	p[2] = (value >> 8) & 0xff;
	p[3] = value & 0xff;
}

static void tag_fixture_put_le32_at(guint8 *p, guint32 value)
{
	p[0] = value & 0xff;
	p[1] = (value >> 8) & 0xff;
	p[2] = (value >> 16) & 0xff;
	p[3] = value >> 24;
}

static gsize tag_fixture_le64(const guint8 *p)
{
	return (gsize) tag_fixture_le32(p) |
	       ((gsize) tag_fixture_le32(p + 4) << 32);
}

static void tag_fixture_put_le64(guint8 *p, gsize value)
{
	tag_fixture_put_le32_at(p, (guint32) value);
	tag_fixture_put_le32_at(p + 4, (guint32) (value >> 32));
}

static guint32 tag_fixture_be24(const guint8 *p)
{
	return ((guint32) p[0] << 16) | ((guint32) p[1] << 8) | p[2];
}

static gchar *tag_fixture_write_ape(const gchar *dir, const gchar *name,
				    gboolean tagged)
{
	static const guint8 zeros[16];
	gchar *path = g_build_filename(dir, name, NULL);
	GByteArray *out = g_byte_array_new();
	GByteArray *items = NULL;
	const gchar *keys[] = { "Title", "Artist", "Album", "Track", "Year" };
	const gchar *values[] = { "Rain", "Trio", "Weather", "3", "2025" };
	guint32 tag_size = 0;

	g_byte_array_append(out, (const guint8 *)"MAC ", 4);
	tag_fixture_put_le16(out, 3990);
	tag_fixture_put_le16(out, 0);
	tag_fixture_put_le32(out, 52);
	tag_fixture_put_le32(out, 24);
	tag_fixture_put_le32(out, 4);
	tag_fixture_put_le32(out, 0);
	tag_fixture_put_le32(out, 16);
	tag_fixture_put_le32(out, 0);
	tag_fixture_put_le32(out, 0);
	g_byte_array_append(out, zeros, 16);
	tag_fixture_put_le16(out, 2000);
	tag_fixture_put_le16(out, 0);
	tag_fixture_put_le32(out, 64);
	tag_fixture_put_le32(out, 64);
	tag_fixture_put_le32(out, 1);
	tag_fixture_put_le16(out, 16);
	tag_fixture_put_le16(out, 1);
	tag_fixture_put_le32(out, 44100);
	tag_fixture_put_le32(out, 80);
	g_byte_array_append(out, zeros, 16);
	if (tagged)
	{
		items = g_byte_array_new();
		for (guint i = 0; i < G_N_ELEMENTS(keys); i++)
		{
			gsize value_len = strlen(values[i]);
			tag_fixture_put_le32(items, value_len);
			tag_fixture_put_le32(items, 0);
			g_byte_array_append(items, (const guint8 *)keys[i],
					    strlen(keys[i]) + 1);
			g_byte_array_append(items, (const guint8 *)values[i],
					    value_len);
		}
		tag_size = items->len + 32;
		g_byte_array_append(out, (const guint8 *)"APETAGEX", 8);
		tag_fixture_put_le32(out, 2000);
		tag_fixture_put_le32(out, tag_size);
		tag_fixture_put_le32(out, G_N_ELEMENTS(keys));
		tag_fixture_put_le32(out, (1U << 31) | (1U << 29));
		g_byte_array_append(out, zeros, 8);
		g_byte_array_append(out, items->data, items->len);
		g_byte_array_append(out, (const guint8 *)"APETAGEX", 8);
		tag_fixture_put_le32(out, 2000);
		tag_fixture_put_le32(out, tag_size);
		tag_fixture_put_le32(out, G_N_ELEMENTS(keys));
		tag_fixture_put_le32(out, 0);
		g_byte_array_append(out, zeros, 8);
		g_byte_array_free(items, TRUE);
	}
	gboolean written = g_file_set_contents(path,
		(const gchar *)out->data, out->len, NULL);

	g_assert_true(written);
	g_byte_array_free(out, TRUE);
	return path;
}

static gboolean tag_fixture_add_flac_comments(const gchar *source,
					      const gchar *dest,
					      const gchar *const *comments,
					      gsize count)
{
	gchar *data = NULL;
	gsize length = 0;

	if (!g_file_get_contents(source, &data, &length, NULL) ||
	    length < 4 || memcmp(data, "fLaC", 4))
	{
		g_free(data);
		return FALSE;
	}
	GByteArray *out = g_byte_array_new();
	g_byte_array_append(out, (const guint8 *)"fLaC", 4);
	gsize pos = 4;
	gboolean found = FALSE;
	while (pos + 4 <= length)
	{
		guint8 header = (guint8) data[pos];
		guint8 type = header & 0x7f;
		guint32 size = tag_fixture_be24((const guint8 *)data + pos + 1);
		gsize body = pos + 4;

		if (size > length - body)
			break;
		if (type != 4)
		{
			g_byte_array_append(out, (const guint8 *)data + pos,
					    4 + size);
			pos = body + size;
			continue;
		}
		if (size < 8)
			break;
		const guint8 *block = (const guint8 *)data + body;
		guint32 vendor_len = tag_fixture_le32(block);
		gsize entries_start = 4 + vendor_len + 4;

		if (entries_start > size)
			break;
		guint32 old_count = tag_fixture_le32(block + 4 + vendor_len);
		GByteArray *new_block = g_byte_array_new();
		gsize p = entries_start;
		gboolean valid = TRUE;

		tag_fixture_put_le32(new_block, vendor_len);
		g_byte_array_append(new_block, block + 4, vendor_len);
		tag_fixture_put_le32(new_block, old_count + (guint32) count);
		for (guint32 i = 0; i < old_count && valid; i++)
		{
			if (p + 4 > size)
			{
				valid = FALSE;
				break;
			}
			guint32 len = tag_fixture_le32(block + p);
			p += 4;
			if (len > size - p)
			{
				valid = FALSE;
				break;
			}
			tag_fixture_put_le32(new_block, len);
			g_byte_array_append(new_block, block + p, len);
			p += len;
		}
		if (valid)
		{
			for (gsize i = 0; i < count; i++)
			{
				gsize len = strlen(comments[i]);
				tag_fixture_put_le32(new_block, (guint32) len);
				g_byte_array_append(new_block,
					(const guint8 *)comments[i], len);
			}
			g_byte_array_append(out,
				(const guint8[]){ (header & 0x80) | 4,
				new_block->len >> 16,
				(new_block->len >> 8) & 0xff,
				new_block->len & 0xff }, 4);
			g_byte_array_append(out, new_block->data,
					    new_block->len);
			found = TRUE;
		}
		g_byte_array_free(new_block, TRUE);
		if (!valid)
			break;
		pos = body + size;
	}
	gboolean written = found &&
		g_file_set_contents(dest, (const gchar *)out->data, out->len,
				    NULL);
	g_byte_array_free(out, TRUE);
	g_free(data);
	return written;
}

#endif
