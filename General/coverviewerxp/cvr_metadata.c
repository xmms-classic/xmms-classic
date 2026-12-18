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

CvrTrackInfo *cvr_track_info_from_file(const gchar *filename)
{
	CvrTrackInfo *info = cvr_track_info_new();
	GMappedFile *mapped;
	const guint8 *data;
	gsize len;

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
			cvr_ogg_parse(data, len, info);
		else if (len >= 4 && data[0] == 'f' && data[1] == 'L' &&
			 data[2] == 'a' && data[3] == 'C')
			cvr_flac_parse(data, len, info);
		else
			cvr_id3_parse(data, len, info);
		g_mapped_file_unref(mapped);
	}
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
