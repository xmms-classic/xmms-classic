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

static guint32 le32(const guint8 *p)
{
	return p[0] | ((guint32) p[1] << 8) | ((guint32) p[2] << 16) |
	       ((guint32) p[3] << 24);
}

static guint32 be32(const guint8 *p)
{
	return ((guint32) p[0] << 24) | ((guint32) p[1] << 16) |
	       ((guint32) p[2] << 8) | p[3];
}

static void set_string(gchar **field, const gchar *value, gsize len)
{
	gchar *text;

	if (*field)
		return;
	text = g_utf8_make_valid(value, (gssize) len);
	g_strstrip(text);
	if (*text)
		*field = text;
	else
		g_free(text);
}

static void parse_picture(const guint8 *data, gsize len,
			  CvrTrackInfo *info)
{
	guint32 mime_len, desc_len, image_len;
	gsize pos = 4;

	if (info->cover || len < 32)
		return;
	mime_len = be32(data + pos);
	pos += 4;
	if (pos + mime_len + 4 > len)
		return;
	pos += mime_len;
	desc_len = be32(data + pos);
	pos += 4;
	if (pos + desc_len + 20 > len)
		return;
	pos += desc_len + 16;
	image_len = be32(data + pos);
	pos += 4;
	if (pos + image_len > len)
		return;
	if (image_len > 0)
		info->cover = g_bytes_new(data + pos, image_len);
}

static void apply_comment(CvrTrackInfo *info, const gchar *entry, gsize len)
{
	const gchar *eq = memchr(entry, '=', len);
	gchar *key;
	gsize key_len, value_len;

	if (!eq)
		return;
	key_len = (gsize) (eq - entry);
	value_len = len - key_len - 1;
	key = g_ascii_strdown(entry, (gssize) key_len);
	if (!strcmp(key, "title"))
		set_string(&info->title, eq + 1, value_len);
	else if (!strcmp(key, "artist"))
		set_string(&info->artist, eq + 1, value_len);
	else if (!strcmp(key, "album"))
		set_string(&info->album, eq + 1, value_len);
	else if (!strcmp(key, "albumartist") ||
		 !strcmp(key, "album_artist") ||
		 !strcmp(key, "album artist"))
		set_string(&info->album_artist, eq + 1, value_len);
	else if (!strcmp(key, "tracknumber"))
		set_string(&info->track, eq + 1, value_len);
	else if (!strcmp(key, "discnumber") || !strcmp(key, "disc"))
		set_string(&info->disc, eq + 1, value_len);
	else if (!strcmp(key, "composer"))
		set_string(&info->composer, eq + 1, value_len);
	else if (!strcmp(key, "date") || !strcmp(key, "year"))
		set_string(&info->year, eq + 1, value_len);
	else if (!strcmp(key, "metadata_block_picture") && info &&
		 !info->cover)
	{
		gchar *encoded = g_strndup(eq + 1, value_len);
		gsize decoded_len = 0;
		guchar *decoded = g_base64_decode(encoded, &decoded_len);

		if (decoded)
			parse_picture(decoded, decoded_len, info);
		g_free(decoded);
		g_free(encoded);
	}
	g_free(key);
}

static gboolean parse_vorbis_comments(const guint8 *data, gsize len,
				      CvrTrackInfo *info)
{
	guint32 vendor_len, count, i;
	gsize pos;

	if (len < 8)
		return FALSE;
	vendor_len = le32(data);
	if ((gsize) vendor_len + 4 > len)
		return FALSE;
	pos = 4 + vendor_len;
	if (pos + 4 > len)
		return FALSE;
	count = le32(data + pos);
	pos += 4;
	for (i = 0; i < count; i++)
	{
		guint32 entry_len;

		if (pos + 4 > len)
			break;
		entry_len = le32(data + pos);
		pos += 4;
		if (entry_len > len - pos)
			break;
		apply_comment(info, (const gchar *) data + pos, entry_len);
		pos += entry_len;
	}
	return TRUE;
}

static gboolean parse_ogg_vorbis(const guint8 *data, gsize len,
				 CvrTrackInfo *info)
{
	GByteArray *packet = g_byte_array_new();
	gsize pos = 0;
	gint packet_index = 0;
	gboolean result = FALSE;

	while (pos + 27 <= len && memcmp(data + pos, "OggS", 4) == 0)
	{
		guint8 segments = data[pos + 26];
		const guint8 *table;
		const guint8 *payload;
		gsize payload_len = 0, offsets;
		guint i;

		if (pos + 27 + segments > len)
			break;
		table = data + pos + 27;
		for (i = 0; i < segments; i++)
			payload_len += table[i];
		offsets = pos + 27 + segments;
		if (offsets + payload_len > len)
			break;
		payload = data + offsets;
		for (i = 0; i < segments; i++)
		{
			guint8 seg_len = table[i];

			if (packet->len + seg_len > 8 * 1024 * 1024)
			{
				g_byte_array_free(packet, TRUE);
				return FALSE;
			}
			g_byte_array_append(packet, payload, seg_len);
			payload += seg_len;
			if (seg_len < 255)
			{
				if (packet_index == 1 && packet->len >= 7 &&
				    packet->data[0] == 3 &&
				    memcmp(packet->data + 1, "vorbis", 6) == 0)
				{
					result = parse_vorbis_comments(
						packet->data + 7,
						packet->len - 7, info);
					g_byte_array_free(packet, TRUE);
					return result;
				}
				packet_index++;
				g_byte_array_set_size(packet, 0);
			}
		}
		pos = offsets + payload_len;
	}
	g_byte_array_free(packet, TRUE);
	return FALSE;
}

static gboolean parse_flac(const guint8 *data, gsize len, CvrTrackInfo *info)
{
	gsize pos = 4;
	gboolean found = FALSE;

	while (pos + 4 <= len)
	{
		guint8 header = data[pos];
		guint8 type = header & 0x7f;
		guint32 block_len = ((guint32) data[pos + 1] << 16) |
				    ((guint32) data[pos + 2] << 8) |
				    data[pos + 3];

		pos += 4;
		if (block_len > len - pos)
			break;
		if (type == 4)
			found = parse_vorbis_comments(data + pos, block_len,
						      info) || found;
		else if (type == 6)
			parse_picture(data + pos, block_len, info);
		pos += block_len;
		if (header & 0x80)
			break;
	}
	return found;
}

gboolean cvr_ogg_parse(const guint8 *data, gsize len, CvrTrackInfo *info)
{
	return parse_ogg_vorbis(data, len, info);
}

gboolean cvr_flac_parse(const guint8 *data, gsize len, CvrTrackInfo *info)
{
	return parse_flac(data, len, info);
}
