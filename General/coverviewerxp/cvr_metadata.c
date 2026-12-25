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
#include "Input/audio-tags.h"

#include <string.h>

CvrTrackInfo *cvr_track_info_new(void)
{
	return g_new0(CvrTrackInfo, 1);
}

void cvr_track_info_free(CvrTrackInfo *info)
{
	if (!info)
		return;
	g_free(info->title);
	g_free(info->artist);
	g_free(info->album);
	g_free(info->track);
	g_free(info->year);
	g_free(info->album_artist);
	g_free(info->disc);
	g_free(info->composer);
	if (info->cover)
		g_bytes_unref(info->cover);
	g_free(info);
}

static gboolean is_all_digits(const gchar *text)
{
	if (!text || !*text)
		return FALSE;
	while (*text)
	{
		if (!g_ascii_isdigit(*text))
			return FALSE;
		text++;
	}
	return TRUE;
}

static void fill_from_filename(CvrTrackInfo *info, const gchar *filename)
{
	gchar *base, *dot, *work, *left, *right, *sep;

	if (!filename || !*filename)
		return;
	base = g_path_get_basename(filename);
	dot = strrchr(base, '.');
	if (dot && dot != base)
		*dot = '\0';
	work = g_strstrip(g_strdup(base));
	sep = strstr(work, " - ");
	if (sep)
	{
		*sep = '\0';
		left = g_strstrip(work);
		right = g_strstrip(sep + 3);
		if (is_all_digits(left))
		{
			sep = strstr(right, " - ");
			if (sep)
			{
				*sep = '\0';
				left = g_strstrip(right);
				right = g_strstrip(sep + 3);
			}
		}
		if (!info->artist && *left)
			info->artist = g_strdup(left);
		if (!info->title && *right)
			info->title = g_strdup(right);
	}
	if (!info->title && *work)
		info->title = g_strdup(work);
	g_free(work);
	g_free(base);
}

static void fill_from_provider(const gchar *filename, CvrTrackInfo *info)
{
	AudioTags tags;

	if (!audio_tags_read_local(filename, &tags))
		return;
	if (!info->title && tags.title)
		info->title = g_strdup(tags.title);
	if (!info->artist && tags.artist)
		info->artist = g_strdup(tags.artist);
	if (!info->album && tags.album)
		info->album = g_strdup(tags.album);
	if (!info->track && tags.track > 0)
		info->track = g_strdup_printf("%d", tags.track);
	if (!info->year && tags.year > 0)
		info->year = g_strdup_printf("%d", tags.year);
	if (!info->album_artist && tags.album_artist)
		info->album_artist = g_strdup(tags.album_artist);
	if (!info->disc && tags.disc > 0)
		info->disc = g_strdup_printf("%d", tags.disc);
	if (!info->composer && tags.composer)
		info->composer = g_strdup(tags.composer);
	audio_tags_clear(&tags);
}

static void fill_artwork_from_provider(const gchar *filename,
				       CvrTrackInfo *info)
{
	AudioArtwork artwork;

	if (info->cover)
		return;
	if (!audio_artwork_read_local(filename, AUDIO_ARTWORK_MAX_BYTES,
				      AUDIO_ARTWORK_MAX_PIXELS, &artwork))
		return;
	info->cover = g_bytes_ref(artwork.bytes);
	audio_artwork_clear(&artwork);
}

CvrTrackInfo *cvr_track_info_from_file(const gchar *filename)
{
	CvrTrackInfo *info = cvr_track_info_new();
	GMappedFile *mapped;
	const guint8 *data;
	gsize len;
	gboolean parsed = FALSE;

	if (!filename || !*filename)
		return info;
	if (strstr(filename, "://") != NULL)
	{
		info->title = g_strdup(filename);
		return info;
	}
	mapped = g_mapped_file_new(filename, FALSE, NULL);
	if (mapped)
	{
		data = (const guint8 *) g_mapped_file_get_contents(mapped);
		len = g_mapped_file_get_length(mapped);
		if (len >= 4 && data[0] == 'O' && data[1] == 'g' &&
		    data[2] == 'g' && data[3] == 'S')
			parsed = cvr_ogg_parse(data, len, info);
		else if (len >= 4 && data[0] == 'f' && data[1] == 'L' &&
			 data[2] == 'a' && data[3] == 'C')
			parsed = cvr_flac_parse(data, len, info);
		else
			parsed = cvr_id3_parse(data, len, info);
		g_mapped_file_unref(mapped);
	}
	if (!parsed)
		fill_from_provider(filename, info);
	if (!info->cover)
		fill_artwork_from_provider(filename, info);
	fill_from_filename(info, filename);
	return info;
}

CvrTrackInfo *cvr_track_info_from_title(const gchar *title)
{
	CvrTrackInfo *info = cvr_track_info_new();
	const gchar *sep;

	if (!title)
		return info;
	sep = strstr(title, " - ");
	if (sep)
	{
		info->artist = g_strndup(title, sep - title);
		info->title = g_strdup(sep + 3);
	}
	else
		info->title = g_strdup(title);
	return info;
}
