#include "test-ffaudio-fixture.h"

static void append_u16le(GByteArray *out, guint16 value)
{
	guint8 bytes[2] = { value & 0xff, (value >> 8) & 0xff };

	g_byte_array_append(out, bytes, sizeof bytes);
}

static void append_u32le(GByteArray *out, guint32 value)
{
	guint8 bytes[4] = {
		value & 0xff, (value >> 8) & 0xff,
		(value >> 16) & 0xff, (value >> 24) & 0xff
	};

	g_byte_array_append(out, bytes, sizeof bytes);
}

typedef struct
{
	GByteArray *bytes;
	guint8 current;
	guint used;
} ApeBits;

static void ape_put_bit(ApeBits *writer, guint bit)
{
	writer->current = (writer->current << 1) | (bit ? 1 : 0);
	if (++writer->used == 8)
	{
		g_byte_array_append(writer->bytes, &writer->current, 1);
		writer->current = 0;
		writer->used = 0;
	}
}

static void ape_put_bits(ApeBits *writer, guint32 value, guint bits)
{
	for (guint i = 0; i < bits; i++)
		ape_put_bit(writer, (value >> (bits - 1 - i)) & 1);
}

static void ape_write_array_zeros(ApeBits *writer, guint count)
{
	for (guint i = 0; i < count && i < 5; i++)
	{
		ape_put_bit(writer, 1);
		ape_put_bits(writer, 0, 10);
	}
	for (guint i = 5; i < count; i++)
		ape_put_bit(writer, 1);
}

static void ape_write_3860_zeros(ApeBits *writer, guint count)
{
	guint32 k = 10, ksum = (1u << 10) * 16;

	for (guint i = 0; i < count; i++)
	{
		ape_put_bit(writer, 1);
		ape_put_bits(writer, 0, k);
		ksum -= (ksum + 8) >> 4;
		if (ksum < (k ? 1u << (k + 4) : 0))
			k--;
		else if (ksum >= (1u << (k + 5)) && k < 24)
			k++;
	}
}

static GByteArray *ape_silence_frame(guint samples, guint channels,
				     guint version)
{
	if (version >= 3900)
	{
		GByteArray *out = g_byte_array_new();

		append_u32le(out, 0x80000000u);
		append_u32le(out, channels == 2 ? 3 : 1);
		append_u32le(out, 0);
		return out;
	}
	ApeBits writer = { g_byte_array_new(), 0, 0 };

	ape_put_bits(&writer, 0, 32);
	if (version >= 3860)
	{
		ape_write_3860_zeros(&writer, samples);
		if (channels == 2)
			ape_write_3860_zeros(&writer, samples);
	}
	else
	{
		ape_write_array_zeros(&writer, samples);
		if (channels == 2)
			ape_write_array_zeros(&writer, samples);
	}
	if (writer.used)
		ape_put_bits(&writer, 0, 8 - writer.used);
	while (writer.bytes->len % 4)
	{
		guint8 zero = 0;

		g_byte_array_append(writer.bytes, &zero, 1);
	}
	GByteArray *out = g_byte_array_new();

	for (gsize i = 0; i < writer.bytes->len; i += 4)
		for (gsize j = 4; j > 0; j--)
			g_byte_array_append(out, &writer.bytes->data[i + j - 1], 1);
	g_byte_array_unref(writer.bytes);
	return out;
}

GByteArray *ffaudio_fixture_build_ape(guint frames, guint channels,
				      guint version, guint bps)
{
	if (!frames || channels < 1 || channels > 2 ||
	    version < 3800 || version > 3990 ||
	    (bps != 8 && bps != 16 && bps != 24))
		return NULL;
	const guint compression = 2000;
	guint blocks = version >= 3950 ? 73728 * 4 :
		((version >= 3900 || compression >= 4000) ? 73728 : 9216);
	guint nframes = MAX(1, (frames + blocks - 1) / blocks);
	guint final = frames - blocks * (nframes - 1);
	GByteArray *payloads[64];
	GByteArray *out = g_byte_array_new();

	g_assert_cmpuint(nframes, <=, G_N_ELEMENTS(payloads));
	for (guint i = 0; i < nframes; i++)
	{
		guint count = i + 1 == nframes ? final : blocks;

		payloads[i] = ape_silence_frame(count, channels, version);
	}
	g_byte_array_append(out, (const guint8 *) "MAC ", 4);
	append_u16le(out, version);
	if (version >= 3980)
	{
		guint8 zeros[16] = { 0 };

		append_u16le(out, 0);
		append_u32le(out, 52);
		append_u32le(out, 24);
		append_u32le(out, 4 * nframes);
		append_u32le(out, 0);
		append_u32le(out, 12 * nframes);
		append_u32le(out, 0);
		append_u32le(out, 0);
		g_byte_array_append(out, zeros, sizeof zeros);
		append_u16le(out, compression);
		append_u16le(out, 0);
		append_u32le(out, blocks);
		append_u32le(out, final);
		append_u32le(out, nframes);
		append_u16le(out, bps);
		append_u16le(out, channels);
		append_u32le(out, 48000);
	}
	else
	{
		guint flags = 32 | (bps == 8 ? 1 : (bps == 24 ? 8 : 0));

		append_u16le(out, compression);
		append_u16le(out, flags);
		append_u16le(out, channels);
		append_u32le(out, 48000);
		append_u32le(out, 0);
		append_u32le(out, 0);
		append_u32le(out, nframes);
		append_u32le(out, final);
	}
	gsize header = out->len;
	gsize bittable = version < 3810 ? nframes : 0;
	gsize position = header + 4 * nframes + bittable;

	for (guint i = 0; i < nframes; i++)
	{
		append_u32le(out, i ? position : 0);
		position += payloads[i]->len;
	}
	guint8 zeros[64] = { 0 };

	g_byte_array_append(out, zeros, bittable);
	for (guint i = 0; i < nframes; i++)
	{
		g_byte_array_append(out, payloads[i]->data, payloads[i]->len);
		g_byte_array_unref(payloads[i]);
	}
	return out;
}
