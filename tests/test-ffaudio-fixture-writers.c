#include <string.h>
#include "test-ffaudio-fixture.h"
#include "asf-fixture.h"

static void append_u32le(GByteArray *out, guint32 value)
{
	guint8 bytes[4] = {
		value & 0xff, (value >> 8) & 0xff,
		(value >> 16) & 0xff, (value >> 24) & 0xff
	};

	g_byte_array_append(out, bytes, sizeof bytes);
}

static void append_u16le(GByteArray *out, guint16 value)
{
	guint8 bytes[2] = { value & 0xff, (value >> 8) & 0xff };

	g_byte_array_append(out, bytes, sizeof bytes);
}

static void append_utf16le(GByteArray *out, const char *text)
{
	glong units = 0;
	gunichar2 *utf16 = g_utf8_to_utf16(text, -1, NULL, &units, NULL);

	g_assert_nonnull(utf16);
	for (glong i = 0; i < units; i++)
		append_u16le(out, utf16[i]);
	g_free(utf16);
	append_u16le(out, 0);
}

static void append_syncsafe(GByteArray *out, guint32 value)
{
	guint8 bytes[4] = {
		(value >> 21) & 0x7f, (value >> 14) & 0x7f,
		(value >> 7) & 0x7f, value & 0x7f
	};

	g_byte_array_append(out, bytes, sizeof bytes);
}

static void append_id3_frame(GByteArray *out, const char id[4],
			     const char *value)
{
	gsize length = strlen(value) + 2;

	g_byte_array_append(out, (const guint8 *) id, 4);
	append_syncsafe(out, length);
	guint8 flags[2] = { 0, 0 };
	g_byte_array_append(out, flags, sizeof flags);
	guint8 encoding = 3;
	g_byte_array_append(out, &encoding, 1);
	g_byte_array_append(out, (const guint8 *) value, strlen(value));
	guint8 nul = 0;
	g_byte_array_append(out, &nul, 1);
}

GByteArray *ffaudio_fixture_id3v24_tag(void)
{
	GByteArray *frames = g_byte_array_new();

	append_id3_frame(frames, "TPE1", "Trio");
	append_id3_frame(frames, "TIT2", "Rain");
	append_id3_frame(frames, "TALB", "Weather");
	append_id3_frame(frames, "TRCK", "3");
	append_id3_frame(frames, "TDRC", "2025");
	GByteArray *tag = g_byte_array_new();
	static const guint8 header[6] = { 'I', 'D', '3', 4, 0, 0 };

	g_byte_array_append(tag, header, sizeof header);
	append_syncsafe(tag, frames->len);
	g_byte_array_append(tag, frames->data, frames->len);
	g_byte_array_unref(frames);
	return tag;
}

static void append_ape_item(GByteArray *out, const char *key,
			    const char *value)
{
	gsize length = strlen(value);

	append_u32le(out, length);
	append_u32le(out, 0);
	g_byte_array_append(out, (const guint8 *) key, strlen(key));
	guint8 nul = 0;
	g_byte_array_append(out, &nul, 1);
	g_byte_array_append(out, (const guint8 *) value, length);
}

void ffaudio_fixture_append_ape_tag(GByteArray *out)
{
	gsize start = out->len;
	static const struct { const char *key, *value; } items[] = {
		{ "Title", "Rain" }, { "Artist", "Trio" },
		{ "Album", "Weather" }, { "Track", "3" },
		{ "Year", "2025" },
	};

	for (gsize i = 0; i < G_N_ELEMENTS(items); i++)
		append_ape_item(out, items[i].key, items[i].value);
	gsize tag_size = out->len - start + 32;

	g_byte_array_append(out, (const guint8 *) "APETAGEX", 8);
	append_u32le(out, 2000);
	append_u32le(out, tag_size);
	append_u32le(out, G_N_ELEMENTS(items));
	append_u32le(out, 0);
	guint8 reserved[8] = { 0 };
	g_byte_array_append(out, reserved, sizeof reserved);
}

static void append_varlen(GByteArray *out, guint64 value)
{
	guint8 groups[10];
	guint count = 1;

	groups[9] = value & 0x7f;
	value >>= 7;
	while (value)
	{
		groups[10 - ++count] = value & 0x7f;
		value >>= 7;
	}
	for (guint i = 0; i < count; i++)
	{
		guint8 byte = groups[10 - count + i];

		if (i + 1 < count)
			byte |= 0x80;
		g_byte_array_append(out, &byte, 1);
	}
}

static guint varlen_length(guint64 value)
{
	guint length = 1;

	while (value >= 0x80)
	{
		value >>= 7;
		length++;
	}
	return length;
}

static void append_mpc8_chunk(GByteArray *out, const char tag[2],
			      const guint8 *payload, gsize length)
{
	gsize n = 1;
	guint64 value = length + 2 + n;

	while (varlen_length(value) != n)
	{
		n = varlen_length(value);
		value = length + 2 + n;
	}
	g_byte_array_append(out, (const guint8 *) tag, 2);
	append_varlen(out, value);
	g_byte_array_append(out, payload, length);
}

static gint64 write_bits(guint32 *words, gint64 bitpos, guint32 value,
			 guint bits)
{
	for (guint i = 0; i < bits; i++)
	{
		if (value & (1u << (bits - 1 - i)))
		{
			gint64 index = bitpos / 32;
			guint word_bit = 31 - (bitpos % 32);

			words[index] |= 1u << word_bit;
		}
		bitpos++;
	}
	return bitpos;
}

static void append_words_little_endian(GByteArray *out, const guint32 *words,
				       gsize word_count)
{
	for (gsize i = 0; i < word_count; i++)
		append_u32le(out, words[i]);
}

GByteArray *ffaudio_fixture_build_mpc7(guint frames)
{
	if (frames == 0)
		return NULL;
	guint fcount = (frames + 1151) / 1152;
	guint32 extradata[4] = { 0 };

	write_bits(extradata, 15, 1, 1);
	write_bits(extradata, 97, 1152, 11);
	GByteArray *out = g_byte_array_new();
	guint8 header[8] = { 'M', 'P', '+', 0x07,
		fcount & 0xff, (fcount >> 8) & 0xff,
		(fcount >> 16) & 0xff, (fcount >> 24) & 0xff };

	g_byte_array_append(out, header, sizeof header);
	append_words_little_endian(out, extradata, 4);
	gsize word_count = fcount * 4 + 16;
	guint32 *words = g_new0(guint32, word_count);
	guint pos = 0;
	guint curbits = 8;
	guint last_end = 0;

	for (guint f = 0; f < fcount; f++)
	{
		gint64 cursor = (gint64) pos * 8 + curbits;

		write_bits(words, cursor, 8, 20);
		guint total = curbits + 20 + 8;
		guint size = ((total + 31) & ~31u) / 8;
		guint next_c = total & 31;

		last_end = pos + size;
		pos = pos + size - (next_c ? 4 : 0);
		curbits = next_c;
	}
	gsize used_words = (last_end + 3) / 4;

	for (gsize i = 0; i < used_words; i++)
		append_u32le(out, words[i]);
	g_free(words);
	return out;
}

typedef struct
{
	GByteArray *bytes;
	guint8 current;
	guint used;
} BitWriter;

static void put_bit(BitWriter *writer, guint bit)
{
	writer->current = (writer->current << 1) | (bit ? 1 : 0);
	if (++writer->used == 8)
	{
		g_byte_array_append(writer->bytes, &writer->current, 1);
		writer->current = 0;
		writer->used = 0;
	}
}

static void put_bits(BitWriter *writer, guint32 value, guint bits)
{
	for (guint i = 0; i < bits; i++)
		put_bit(writer, (value >> (bits - 1 - i)) & 1);
}

static void put_gb_v(BitWriter *writer, guint32 value)
{
	guint8 groups[5];
	guint count = 1;

	groups[4] = value & 0x7f;
	value >>= 7;
	while (value)
	{
		groups[5 - ++count] = value & 0x7f;
		value >>= 7;
	}
	for (guint i = 0; i < count; i++)
	{
		put_bit(writer, i + 1 < count);
		put_bits(writer, groups[5 - count + i], 7);
	}
}

static void put_unary_delta(BitWriter *writer, gint32 delta)
{
	guint32 raw = delta >= 0 ? (guint32) delta * 2 :
		(guint32) (-delta) * 2 + 1;
	guint quotient = raw >> 12;

	for (guint i = 0; i < quotient; i++)
		put_bit(writer, 0);
	put_bit(writer, 1);
	put_bits(writer, raw & 0xfff, 12);
}

static GByteArray *build_mpc8_seek_table(const guint *positions,
					 guint fcount)
{
	BitWriter writer = { g_byte_array_new(), 0, 0 };

	put_gb_v(&writer, fcount);
	put_bits(&writer, 0, 4);
	put_gb_v(&writer, positions[0]);
	put_gb_v(&writer, fcount > 1 ? positions[1] : positions[0]);
	for (guint i = 2; i < fcount; i++)
	{
		gint32 predicted = (gint32) positions[i - 1] * 2 -
			(gint32) positions[i - 2];

		put_unary_delta(&writer, (gint32) positions[i] - predicted);
	}
	if (writer.used)
		put_bits(&writer, 0, 8 - writer.used);
	return writer.bytes;
}

GByteArray *ffaudio_fixture_build_mpc8(guint frames, guint channels)
{
	if (frames == 0 || channels < 1 || channels > 16)
		return NULL;
	guint fcount = (frames + 1151) / 1152;
	guint64 samples = (guint64) fcount * 1152;
	guint8 crc[4] = { 1, 0, 0, 0 };
	guint8 version = 8;
	guint8 extradata[2] = { 0x20, (guint8) ((channels - 1) << 4) };
	GByteArray *sh = g_byte_array_new();

	g_byte_array_append(sh, crc, sizeof crc);
	g_byte_array_append(sh, &version, 1);
	append_varlen(sh, samples);
	append_varlen(sh, 0);
	g_byte_array_append(sh, extradata, sizeof extradata);
	GByteArray *sh_chunk = g_byte_array_new();

	append_mpc8_chunk(sh_chunk, "SH", sh->data, sh->len);
	g_byte_array_unref(sh);
	static const guint8 audio[4] = { 0, 0, 0, 0 };
	GByteArray *ap_chunk = g_byte_array_new();

	append_mpc8_chunk(ap_chunk, "AP", audio, sizeof audio);
	guint *positions = g_new0(guint, fcount);
	GByteArray *st_chunk = NULL;

	for (guint round = 0; round < 8; round++)
	{
		GByteArray *st = build_mpc8_seek_table(positions, fcount);

		g_clear_pointer(&st_chunk, g_byte_array_unref);
		st_chunk = g_byte_array_new();
		append_mpc8_chunk(st_chunk, "ST", st->data, st->len);
		g_byte_array_unref(st);
		guint base = 4 + sh_chunk->len + 4 + st_chunk->len;
		gboolean stable = TRUE;

		for (guint i = 0; i < fcount; i++)
		{
			guint value = base + i * ap_chunk->len;

			if (positions[i] != value)
			{
				positions[i] = value;
				stable = FALSE;
			}
		}
		if (stable)
			break;
	}
	g_free(positions);
	GByteArray *out = g_byte_array_new();

	g_byte_array_append(out, (const guint8 *) "MPCK", 4);
	g_byte_array_append(out, sh_chunk->data, sh_chunk->len);
	g_byte_array_unref(sh_chunk);
	static const guint8 seek_offset_chunk[4] = { 'S', 'O', 4, 4 };

	g_byte_array_append(out, seek_offset_chunk, sizeof seek_offset_chunk);
	g_byte_array_append(out, st_chunk->data, st_chunk->len);
	g_byte_array_unref(st_chunk);
	for (guint f = 0; f < fcount; f++)
		g_byte_array_append(out, ap_chunk->data, ap_chunk->len);
	g_byte_array_unref(ap_chunk);
	static const guint8 empty[1] = { 0 };

	append_mpc8_chunk(out, "SE", empty, 0);
	return out;
}

static guint32 ogg_crc(const guint8 *data, gsize length)
{
	guint32 crc = 0;

	for (gsize i = 0; i < length; i++)
	{
		crc ^= (guint32) data[i] << 24;
		for (guint bit = 0; bit < 8; bit++)
			crc = (crc & 0x80000000u) ?
				(crc << 1) ^ 0x04c11db7u : crc << 1;
	}
	return crc;
}

gboolean ffaudio_fixture_set_opus_gain(GByteArray *bytes, gint16 gain)
{
	gsize pos = 0;

	while (pos + 27 <= bytes->len)
	{
		if (memcmp(bytes->data + pos, "OggS", 4) != 0)
			return FALSE;
		guint segments = bytes->data[pos + 26];
		if (pos + 27 + segments > bytes->len)
			return FALSE;
		gsize payload = 0;

		for (guint i = 0; i < segments; i++)
			payload += bytes->data[pos + 27 + i];
		gsize end = pos + 27 + segments + payload;
		if (end > bytes->len)
			return FALSE;
		gsize body = pos + 27 + segments;
		for (gsize i = 0; i + 16 <= payload; i++)
			if (memcmp(bytes->data + body + i, "OpusHead", 8) == 0 &&
			    payload - i >= 19)
			{
				gsize at = body + i + 16;
				bytes->data[at] = (guint8) ((guint16) gain & 0xff);
				bytes->data[at + 1] = (guint8) (((guint16) gain >> 8) & 0xff);
				memset(bytes->data + pos + 22, 0, 4);
				guint32 crc = ogg_crc(bytes->data + pos, end - pos);
				bytes->data[pos + 22] = crc & 0xff;
				bytes->data[pos + 23] = (crc >> 8) & 0xff;
				bytes->data[pos + 24] = (crc >> 16) & 0xff;
				bytes->data[pos + 25] = (crc >> 24) & 0xff;
				return TRUE;
			}
		pos = end;
	}
	return FALSE;
}

gboolean ffaudio_fixture_set_ogg_unknown_duration(GByteArray *bytes)
{
	gsize pos = 0;
	guint audio_pages = 0;

	while (pos + 27 <= bytes->len)
	{
		if (memcmp(bytes->data + pos, "OggS", 4) != 0)
			return FALSE;
		guint segments = bytes->data[pos + 26];

		if (pos + 27 + segments > bytes->len)
			return FALSE;
		gsize payload = 0;

		for (guint i = 0; i < segments; i++)
			payload += bytes->data[pos + 27 + i];
		gsize end = pos + 27 + segments + payload;

		if (end > bytes->len)
			return FALSE;
		guint32 seq = bytes->data[pos + 18] |
			bytes->data[pos + 19] << 8 |
			bytes->data[pos + 20] << 16 |
			bytes->data[pos + 21] << 24;

		if (seq >= 2)
		{
			memset(bytes->data + pos + 6, 0, 8);
			memset(bytes->data + pos + 22, 0, 4);
			guint32 crc = ogg_crc(bytes->data + pos, end - pos);

			bytes->data[pos + 22] = crc & 0xff;
			bytes->data[pos + 23] = (crc >> 8) & 0xff;
			bytes->data[pos + 24] = (crc >> 16) & 0xff;
			bytes->data[pos + 25] = (crc >> 24) & 0xff;
			audio_pages++;
		}
		pos = end;
	}
	return audio_pages > 0;
}

GByteArray *ffaudio_fixture_asf_metadata(const guint8 *data, gsize length,
					 const char *key, guint16 stream,
					 const char *value)
{
	GByteArray *payload = g_byte_array_new();
	GByteArray *name = g_byte_array_new();
	GByteArray *text = g_byte_array_new();

	append_u16le(payload, 1);
	append_u16le(payload, 0);
	append_u16le(payload, stream);
	append_utf16le(name, key);
	append_u16le(payload, name->len);
	append_u16le(payload, 0);
	append_utf16le(text, value);
	append_u32le(payload, text->len);
	g_byte_array_append(payload, name->data, name->len);
	g_byte_array_append(payload, text->data, text->len);
	GByteArray *out = asf_insert_object(data, length,
					    asf_metadata_library_guid,
					    payload->data, payload->len);

	g_byte_array_unref(text);
	g_byte_array_unref(name);
	g_byte_array_unref(payload);
	return out;
}
