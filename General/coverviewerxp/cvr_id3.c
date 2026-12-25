/*
 * CoverViewerXP plugin for XMMS Classic
 * Copyright (C) 2026 XMMS Classic contributors
 * Based on XMMS CoverViewerXP by Eric "Caligari" Villani (2003-2004)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "cvr_metadata.h"

#include <string.h>

static guint32 read_be32(const guint8 *p)
{
	return ((guint32) p[0] << 24) | ((guint32) p[1] << 16) |
	       ((guint32) p[2] << 8) | p[3];
}

static guint32 read_syncsafe(const guint8 *p)
{
	return ((guint32) (p[0] & 0x7f) << 21) |
	       ((guint32) (p[1] & 0x7f) << 14) |
	       ((guint32) (p[2] & 0x7f) << 7) | (p[3] & 0x7f);
}

static gchar *decode_text(const guint8 *data, gsize len)
{
	guint8 encoding;
	const guint8 *body;
	gsize body_len;
	gchar *result = NULL;

	if (len < 1)
		return NULL;
	encoding = data[0];
	body = data + 1;
	body_len = len - 1;
	if (encoding == 0 || encoding == 3)
	{
		while (body_len > 0 && body[body_len - 1] == 0)
			body_len--;
		if (body_len == 0)
			return NULL;
		if (encoding == 0)
			result = g_convert((const gchar *) body,
					   (gssize) body_len, "UTF-8",
					   "ISO-8859-1", NULL, NULL, NULL);
		else
			result = g_utf8_make_valid((const gchar *) body,
						   (gssize) body_len);
	}
	else if (encoding == 1 || encoding == 2)
	{
		const gchar *from = encoding == 1 ? "UTF-16LE" : "UTF-16BE";
		gsize skip = 0;

		if (encoding == 1 && body_len >= 2)
		{
			if (body[0] == 0xff && body[1] == 0xfe)
			{
				from = "UTF-16LE";
				skip = 2;
			}
			else if (body[0] == 0xfe && body[1] == 0xff)
			{
				from = "UTF-16BE";
				skip = 2;
			}
		}
		body += skip;
		body_len -= skip;
		while (body_len >= 2 && body[body_len - 1] == 0 &&
		       body[body_len - 2] == 0)
			body_len -= 2;
		if (body_len == 0)
			return NULL;
		result = g_convert((const gchar *) body, (gssize) body_len,
				   "UTF-8", from, NULL, NULL, NULL);
		if (!result)
			result = g_utf8_make_valid((const gchar *) body,
						   (gssize) body_len);
	}
	if (result)
		g_strstrip(result);
	return result;
}

static void set_field(gchar **field, gchar *value)
{
	if (!value)
		return;
	if (!*field)
		*field = value;
	else
		g_free(value);
}

static void parse_apic(const guint8 *data, gsize len, CvrTrackInfo *info)
{
	guint8 encoding;
	gsize pos = 1, desc_end;

	if (!info || info->cover || len < 4)
		return;
	encoding = data[0];
	while (pos < len && data[pos] != 0)
		pos++;
	if (pos >= len)
		return;
	pos++;
	if (pos >= len)
		return;
	pos++;
	if (encoding == 1 || encoding == 2)
	{
		desc_end = pos;
		while (desc_end + 1 < len &&
		       !(data[desc_end] == 0 && data[desc_end + 1] == 0))
			desc_end += 2;
		pos = desc_end + 2;
	}
	else
	{
		while (pos < len && data[pos] != 0)
			pos++;
		pos++;
	}
	if (pos < len)
		info->cover = g_bytes_new(data + pos, len - pos);
}

static void handle_frame(const gchar *id, const guint8 *data, gsize len,
			 CvrTrackInfo *info)
{
	if (!strcmp(id, "TIT2") || !strcmp(id, "TT2"))
		set_field(&info->title, decode_text(data, len));
	else if (!strcmp(id, "TPE1") || !strcmp(id, "TP1"))
		set_field(&info->artist, decode_text(data, len));
	else if (!strcmp(id, "TALB") || !strcmp(id, "TAL"))
		set_field(&info->album, decode_text(data, len));
	else if (!strcmp(id, "TPE2") || !strcmp(id, "TP2"))
		set_field(&info->album_artist, decode_text(data, len));
	else if (!strcmp(id, "TRCK") || !strcmp(id, "TRK"))
		set_field(&info->track, decode_text(data, len));
	else if (!strcmp(id, "TPOS") || !strcmp(id, "TPA"))
		set_field(&info->disc, decode_text(data, len));
	else if (!strcmp(id, "TCOM") || !strcmp(id, "TCM"))
		set_field(&info->composer, decode_text(data, len));
	else if (!strcmp(id, "TYER") || !strcmp(id, "TDRC") ||
		 !strcmp(id, "TYE"))
		set_field(&info->year, decode_text(data, len));
	else if ((!strcmp(id, "APIC") || !strcmp(id, "PIC")) && info)
		parse_apic(data, len, info);
}

static gboolean parse_id3v2(const guint8 *data, gsize len, CvrTrackInfo *info)
{
	guint8 major, flags;
	guint32 tag_size, pos, end;
	gboolean found = FALSE;

	if (len < 10 || memcmp(data, "ID3", 3) != 0)
		return FALSE;
	major = data[3];
	flags = data[5];
	if (major < 2 || major > 4)
		return FALSE;
	tag_size = read_syncsafe(data + 6);
	pos = 10;
	end = tag_size + 10;
	if (end > len)
		end = (guint32) len;
	if ((flags & 0x40) && pos + 4 <= end)
	{
		guint32 ext = major == 4 ? read_syncsafe(data + pos) :
			read_be32(data + pos);
		pos += major == 4 ? ext : ext + 4;
	}
	if (pos >= end)
		return FALSE;
	while (pos < end)
	{
		gchar id[5] = { 0 };
		guint32 size;
		guint32 header = major == 2 ? 6 : 10;

		if (data[pos] == 0)
			break;
		if (pos + header > end)
			break;
		if (major == 2)
		{
			memcpy(id, data + pos, 3);
			size = ((guint32) data[pos + 3] << 16) |
			       ((guint32) data[pos + 4] << 8) | data[pos + 5];
		}
		else
		{
			memcpy(id, data + pos, 4);
			size = major == 4 ? read_syncsafe(data + pos + 4) :
				read_be32(data + pos + 4);
		}
		if (!g_ascii_isalnum(id[0]))
			break;
		pos += header;
		if (pos + size > end)
			break;
		handle_frame(id, data + pos, size, info);
		found = TRUE;
		pos += size;
	}
	return found;
}

static gchar *decode_v1_field(const guint8 *data, gsize len)
{
	gsize n = len;
	gchar *out;

	while (n > 0 && (data[n - 1] == 0 || data[n - 1] == ' '))
		n--;
	if (n == 0)
		return NULL;
	out = g_convert((const gchar *) data, (gssize) n, "UTF-8",
			"ISO-8859-1", NULL, NULL, NULL);
	if (out)
		g_strstrip(out);
	return out;
}

static gboolean parse_id3v1(const guint8 *data, gsize len, CvrTrackInfo *info)
{
	const guint8 *tag;
	gchar *value;
	gboolean found = FALSE;

	if (len < 128 || memcmp(data + len - 128, "TAG", 3) != 0)
		return FALSE;
	tag = data + len - 128;
	value = decode_v1_field(tag + 3, 30);
	if (value)
	{
		set_field(&info->title, value);
		found = TRUE;
	}
	value = decode_v1_field(tag + 33, 30);
	if (value)
	{
		set_field(&info->artist, value);
		found = TRUE;
	}
	value = decode_v1_field(tag + 63, 30);
	if (value)
	{
		set_field(&info->album, value);
		found = TRUE;
	}
	value = decode_v1_field(tag + 93, 4);
	if (value)
	{
		set_field(&info->year, value);
		found = TRUE;
	}
	if (tag[125] == 0 && tag[126] != 0)
	{
		gchar *track = g_strdup_printf("%u", tag[126]);
		set_field(&info->track, track);
	}
	return found;
}

gboolean cvr_id3_parse(const guint8 *data, gsize len, CvrTrackInfo *info)
{
	gboolean found = parse_id3v2(data, len, info);

	if (parse_id3v1(data, len, info))
		found = TRUE;
	return found;
}
