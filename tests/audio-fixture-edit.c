#include <glib/gstdio.h>
#include <string.h>
#include "audio-fixture-edit-internal.h"

static guint32 read_be32(const guint8 *p)
{
	return (guint32) p[0] << 24 | (guint32) p[1] << 16 |
		(guint32) p[2] << 8 | p[3];
}

static void write_be32(guint8 *p, guint32 value)
{
	p[0] = value >> 24;
	p[1] = (value >> 16) & 0xff;
	p[2] = (value >> 8) & 0xff;
	p[3] = value & 0xff;
}

static guint32 read_le32(const guint8 *p)
{
	return (guint32) p[0] | (guint32) p[1] << 8 |
		(guint32) p[2] << 16 | (guint32) p[3] << 24;
}

gboolean audio_fixture_read_file(const char *path, GByteArray **out, GError **error)
{
	gchar *data = NULL;
	gsize length = 0;

	if (!g_file_get_contents(path, &data, &length, error))
		return FALSE;
	*out = g_byte_array_new_take((guint8 *) data, length);
	return TRUE;
}

gboolean audio_fixture_write_file(const char *path, const GByteArray *data,
			   GError **error)
{
	return g_file_set_contents(path, (const gchar *) data->data, data->len,
				   error);
}

gboolean audio_fixture_mp4_boxes(const guint8 *data, gsize start, gsize end,
			  const char *target, gsize *found, gsize *found_size)
{
	gsize pos = start;

	while (pos + 8 <= end)
	{
		guint64 size = read_be32(data + pos);
		const gchar *type = (const gchar *) data + pos + 4;
		gsize header = 8;

		if (size == 1)
		{
			if (pos + 16 > end)
				return FALSE;
			size = (guint64) read_be32(data + pos + 8) << 32 |
				read_be32(data + pos + 12);
			header = 16;
		}
		else if (size == 0)
			size = end - pos;
		if (size < header || size > end - pos)
			return FALSE;
		if (target && !memcmp(type, target, 4))
		{
			if (found)
				*found = pos;
			if (found_size)
				*found_size = size;
			return TRUE;
		}
		if (target &&
		    (!memcmp(type, "moov", 4) || !memcmp(type, "trak", 4) ||
		     !memcmp(type, "mdia", 4) || !memcmp(type, "minf", 4) ||
		     !memcmp(type, "stbl", 4) || !memcmp(type, "udta", 4) ||
		     !memcmp(type, "meta", 4)))
		{
			gsize child = pos + header + (!memcmp(type, "meta", 4) ? 4 : 0);

			if (child <= pos + size &&
			    audio_fixture_mp4_boxes(data, child, pos + size, target, found, found_size))
				return TRUE;
		}
		pos += size;
	}
	if (!target)
		return pos == end;
	return FALSE;
}

gboolean audio_fixture_mp4_validate(const guint8 *data, gsize len, gboolean *mdat,
			     gboolean *trailing_ok)
{
	gsize pos = 0;

	if (mdat)
		*mdat = FALSE;
	while (pos < len)
	{
		if (pos + 8 > len)
		{
			if (trailing_ok)
				*trailing_ok = TRUE;
			return trailing_ok != NULL;
		}
		guint64 size = read_be32(data + pos);
		const gchar *type = (const gchar *) data + pos + 4;
		gsize header = 8;

		if (size == 1)
		{
			if (pos + 16 > len)
				return FALSE;
			size = (guint64) read_be32(data + pos + 8) << 32 |
				read_be32(data + pos + 12);
			header = 16;
		}
		else if (size == 0)
			size = len - pos;
		if (size < header || size > len - pos)
			return trailing_ok && mdat && *mdat;
		if (!memcmp(type, "mdat", 4) && mdat)
			*mdat = TRUE;
		pos += size;
	}
	return pos == len;
}

gboolean audio_fixture_wav_scan(const guint8 *data, gsize len, WavLayout *layout)
{
	*layout = (WavLayout){ 0 };
	if (len < 12 || memcmp(data, "RIFF", 4) ||
	    memcmp(data + 8, "WAVE", 4))
		return FALSE;
	layout->riff_size_pos = 4;
	gsize pos = 12;

	while (pos + 8 <= len)
	{
		const gchar *id = (const gchar *) data + pos;
		gsize size = read_le32(data + pos + 4);
		gsize start = pos + 8;

		if (size > len - start)
			return FALSE;
		if (!memcmp(id, "fmt ", 4))
		{
			layout->fmt_pos = pos;
			layout->has_fmt = TRUE;
		}
		else if (!memcmp(id, "data", 4))
		{
			layout->data_pos = pos;
			layout->has_data = TRUE;
		}
		else if (!memcmp(id, "LIST", 4))
		{
			layout->list_pos = pos;
			layout->has_list = TRUE;
		}
		pos = start + size + (size & 1);
	}
	if (pos == len + 1)
		pos = len;
	layout->end = pos;
	return pos == len;
}

FixtureContainer audio_fixture_detect_container(const GByteArray *data)
{
	if (data->len >= 12 && !memcmp(data->data, "RIFF", 4) &&
	    !memcmp(data->data + 8, "WAVE", 4))
		return CONTAINER_WAV;
	if (data->len >= 8 && !memcmp(data->data + 4, "ftyp", 4))
		return CONTAINER_MP4;
	if (data->len >= 3 && !memcmp(data->data, "ID3", 3))
		return CONTAINER_ADTS;
	if (data->len >= 2 && data->data[0] == 0xff &&
	    (data->data[1] & 0xf6) == 0xf0)
		return CONTAINER_ADTS;
	return CONTAINER_WAV;
}

void audio_fixture_fill_pattern(guint8 *dest, gsize count, guint32 seed)
{
	guint32 state = seed ? seed : 0x240u;

	for (gsize i = 0; i < count; i++)
	{
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		dest[i] = (state & 0xff) | 0x01;
	}
}

static void mark_change(GArray *marks, const GByteArray *clean, gsize offset,
			const guint8 after[4])
{
	EditMark mark = { .offset = offset };

	memcpy(mark.before, clean->data + offset, 4);
	memcpy(mark.after, after, 4);
	g_array_append_val(marks, mark);
}

gboolean audio_fixture_mp4_apply_edit(const GByteArray *clean, GByteArray *out,
			       AudioFixtureEditKind kind, gsize count,
			       guint32 seed, GArray *marks, GError **error)
{
	gboolean mdat = FALSE;
	if (!audio_fixture_mp4_validate(clean->data, clean->len, &mdat, NULL) || !mdat)
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
			    "clean fixture is not a valid MP4 box tree with mdat");
		return FALSE;
	}
	if (kind == AUDIO_FIXTURE_EDIT_TRAILING_DATA)
	{
		gsize start = out->len;
		g_byte_array_set_size(out, out->len + count);

		audio_fixture_fill_pattern(out->data + start, count, seed);
		return TRUE;
	}
	if (kind == AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG)
	{
		gsize offset = 0, size = 0;
		if (!audio_fixture_mp4_boxes(clean->data, 0, clean->len, "udta", &offset, &size))
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "clean MP4 fixture has no optional udta tag");
			return FALSE;
		}
		const guint8 replacement[4] = { 'f', 'r', 'e', 'e' };
		memcpy(out->data + offset + 4, replacement, 4);
		mark_change(marks, clean, offset + 4, replacement);
		return TRUE;
	}
	if (kind == AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE)
	{
		if (clean->len < 16 || read_be32(clean->data) < 16 ||
		    memcmp(clean->data + 4, "ftyp", 4))
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "clean MP4 fixture has no leading ftyp box");
			return FALSE;
		}
		const guint8 invalid[4] = { 0xff, 0xff, 0xff, 0xff };
		write_be32(out->data, 0xffffffffu);
		mark_change(marks, clean, 0, invalid);
		return TRUE;
	}
	g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
		    "unsupported MP4 edit");
	return FALSE;
}

gboolean audio_fixture_wav_apply_edit(const GByteArray *clean, GByteArray *out,
			       AudioFixtureEditKind kind, gsize count,
			       guint32 seed, GArray *marks, GError **error)
{
	WavLayout layout;
	if (!audio_fixture_wav_scan(clean->data, clean->len, &layout) ||
	    !layout.has_fmt || !layout.has_data)
	{
		g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
			    "clean fixture is not a complete WAV file");
		return FALSE;
	}
	if (kind == AUDIO_FIXTURE_EDIT_TRAILING_DATA)
	{
		gsize start = out->len;
		g_byte_array_set_size(out, out->len + count);

		audio_fixture_fill_pattern(out->data + start, count, seed);
		return TRUE;
	}
	if (kind == AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG)
	{
		if (!layout.has_list)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "clean WAV fixture has no optional LIST tag");
			return FALSE;
		}
		const guint8 replacement[4] = { 'J', 'U', 'N', 'K' };
		memcpy(out->data + layout.list_pos, replacement, 4);
		mark_change(marks, clean, layout.list_pos, replacement);
		return TRUE;
	}
	if (kind == AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE)
	{
		const guint8 replacement[4] = { 'J', 'U', 'N', 'K' };
		memcpy(out->data + layout.fmt_pos, replacement, 4);
		mark_change(marks, clean, layout.fmt_pos, replacement);
		return TRUE;
	}
	g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
		    "unsupported WAV edit");
	return FALSE;
}

gboolean audio_fixture_adts_apply_edit(const GByteArray *clean, GByteArray *out,
				AudioFixtureEditKind kind, gsize count,
				guint32 seed, GArray *marks, GError **error)
{
	if (kind == AUDIO_FIXTURE_EDIT_TRAILING_DATA)
	{
		gsize start = out->len;
		g_byte_array_set_size(out, out->len + count);

		audio_fixture_fill_pattern(out->data + start, count, seed);
		return TRUE;
	}
	if (kind == AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG)
	{
		if (clean->len < 10 || memcmp(clean->data, "ID3", 3))
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "clean ADTS fixture has no optional ID3 tag");
			return FALSE;
		}
		gsize tag_size = 0;
		for (gsize i = 6; i < 10; i++)
			tag_size = (tag_size << 7) | (clean->data[i] & 0x7f);
		gsize end = 10 + tag_size;
		if (end > clean->len)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "clean ADTS ID3 tag is truncated");
			return FALSE;
		}
		gsize pos = 10;
		guint frames = 0;
		while (pos + 10 <= end)
		{
			gboolean padding = TRUE;
			for (gsize i = 0; i < 4; i++)
				if (clean->data[pos + i])
					padding = FALSE;
			if (padding)
				break;
			gsize payload = 0;
			for (gsize i = 0; i < 4; i++)
				payload = (payload << 7) | (clean->data[pos + 4 + i] & 0x7f);
			if (payload > end - pos - 10)
			{
				g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
					    "clean ADTS ID3 frame is malformed");
				return FALSE;
			}
			const guint8 replacement[4] = { 'X', 'X', 'X', 'X' };
			memcpy(out->data + pos, replacement, 4);
			mark_change(marks, clean, pos, replacement);
			frames++;
			pos += 10 + payload;
		}
		for (; pos < end; pos++)
		{
			if (clean->data[pos])
			{
				g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
					    "clean ADTS ID3 tag has malformed padding");
				return FALSE;
			}
		}
		if (!frames)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "clean ADTS ID3 tag has no complete frames");
			return FALSE;
		}
		return TRUE;
	}
	if (kind == AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE)
	{
		gsize audio = 0;
		if (clean->len >= 10 && !memcmp(clean->data, "ID3", 3))
		{
			gsize tag_size = 0;
			for (gsize i = 6; i < 10; i++)
				tag_size = (tag_size << 7) |
					(clean->data[i] & 0x7f);
			audio = 10 + tag_size;
			if (clean->len >= 10 + tag_size)
				audio += (clean->data[5] & 16) ? 10 : 0;
		}
		if (audio + 4 > clean->len || clean->data[audio] != 0xff ||
		    (clean->data[audio + 1] & 0xf6) != 0xf0)
		{
			g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
				    "clean ADTS fixture has no audio sync word");
			return FALSE;
		}
		const guint8 zero[4] = { 0, 0, 0, 0 };
		memcpy(out->data + audio, zero, 4);
		mark_change(marks, clean, audio, zero);
		return TRUE;
	}
	g_set_error(error, G_FILE_ERROR, G_FILE_ERROR_INVAL,
		    "unsupported ADTS edit");
	return FALSE;
}
