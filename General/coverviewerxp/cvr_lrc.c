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
#include "cvr_lrc.h"

#include <string.h>

typedef struct
{
	gint64 time_ms;
} Timestamp;

static void line_free(gpointer data)
{
	CvrLrcLine *line = data;

	if (!line)
		return;
	g_free(line->text);
	g_free(line);
}

static gboolean parse_uint(const gchar **cursor, gint *value, gint max_digits)
{
	const gchar *p = *cursor;
	gint result = 0;
	gint digits = 0;

	while (g_ascii_isdigit(*p) && digits < max_digits)
	{
		result = result * 10 + (*p - '0');
		p++;
		digits++;
	}
	if (digits == 0)
		return FALSE;
	*cursor = p;
	*value = result;
	return TRUE;
}

static gboolean parse_timestamp(const gchar *text, gint64 *time_ms,
				gint *length)
{
	const gchar *p = text;
	gint minutes, seconds, fraction = 0, digits = 0;
	gint64 ms;

	if (*p != '[')
		return FALSE;
	p++;
	if (!parse_uint(&p, &minutes, 3) || *p != ':')
		return FALSE;
	p++;
	if (!parse_uint(&p, &seconds, 2) || seconds > 59)
		return FALSE;
	if (*p == '.' || *p == ':')
	{
		p++;
		while (g_ascii_isdigit(*p))
		{
			if (digits < 3)
			{
				fraction = fraction * 10 + (*p - '0');
				digits++;
			}
			p++;
		}
		if (digits == 0)
			return FALSE;
		while (digits < 3)
		{
			fraction *= 10;
			digits++;
		}
	}
	if (*p != ']')
		return FALSE;
	p++;
	ms = ((gint64) minutes * 60 + seconds) * 1000 + fraction;
	*time_ms = ms;
	*length = (gint) (p - text);
	return TRUE;
}

static gboolean parse_metadata(const gchar *text, CvrLrc *lrc, gint *length)
{
	const gchar *end = strchr(text, ']');
	gint content_len;
	gchar *content, *colon, *key, *value;

	if (!end || text[0] != '[')
		return FALSE;
	content_len = (gint) (end - text - 1);
	content = g_strndup(text + 1, content_len);
	colon = strchr(content, ':');
	if (!colon)
	{
		g_free(content);
		return FALSE;
	}
	*colon = '\0';
	key = g_ascii_strdown(content, -1);
	value = g_strstrip(g_strdup(colon + 1));
	if (!strcmp(key, "offset"))
	{
		gint64 offset = g_ascii_strtoll(value, NULL, 10);
		if (offset > G_MAXINT)
			offset = G_MAXINT;
		if (offset < G_MININT)
			offset = G_MININT;
		lrc->offset_ms = (gint) offset;
	}
	else if (!strcmp(key, "ti") || !strcmp(key, "ar") ||
		 !strcmp(key, "al") || !strcmp(key, "by") ||
		 !strcmp(key, "length") || !strcmp(key, "tool"))
	{
		g_hash_table_replace(lrc->tags, g_strdup(key), g_strdup(value));
	}
	else
	{
		g_free(key);
		g_free(value);
		g_free(content);
		return FALSE;
	}
	*length = (gint) (end + 1 - text);
	g_free(key);
	g_free(value);
	g_free(content);
	return TRUE;
}

static void add_line(GPtrArray *lines, gint64 time_ms, guint *order,
		     const gchar *text)
{
	CvrLrcLine *line = g_new0(CvrLrcLine, 1);

	line->time_ms = time_ms;
	line->order = (*order)++;
	line->text = g_strdup(text);
	g_ptr_array_add(lines, line);
}

static void parse_line(const gchar *raw, CvrLrc *lrc, GPtrArray *untimed,
		       guint *order)
{
	const gchar *p = raw;
	Timestamp stamps[32];
	gint stamp_count = 0;
	gboolean metadata_only = FALSE;
	gchar *text;

	while (*p == ' ' || *p == '\t')
		p++;
	while (*p == '[')
	{
		gint length = 0;
		gint64 stamp;

		if (parse_timestamp(p, &stamp, &length))
		{
			if (stamp_count < G_N_ELEMENTS(stamps))
			{
				stamps[stamp_count].time_ms = stamp;
				stamp_count++;
			}
			p += length;
			metadata_only = FALSE;
			continue;
		}
		if (parse_metadata(p, lrc, &length))
		{
			p += length;
			metadata_only = TRUE;
			continue;
		}
		break;
	}
	if (*p)
		metadata_only = FALSE;
	text = g_strstrip(g_strdup(p));
	if (!*text)
	{
		g_free(text);
		return;
	}
	if (stamp_count > 0)
	{
		gint i;

		for (i = 0; i < stamp_count; i++)
			add_line(lrc->lines, stamps[i].time_ms, order, text);
	}
	else if (!metadata_only)
		add_line(untimed, -1, order, text);
	g_free(text);
}

static gint line_compare(gconstpointer a, gconstpointer b)
{
	const CvrLrcLine *la = *(const CvrLrcLine *const *) a;
	const CvrLrcLine *lb = *(const CvrLrcLine *const *) b;

	if (la->time_ms < lb->time_ms)
		return -1;
	if (la->time_ms > lb->time_ms)
		return 1;
	if (la->order < lb->order)
		return -1;
	if (la->order > lb->order)
		return 1;
	return 0;
}

CvrLrc *cvr_lrc_parse(const gchar *text)
{
	CvrLrc *lrc = g_new0(CvrLrc, 1);
	GPtrArray *untimed;
	gchar **raw_lines;
	guint order = 0;
	guint i;

	lrc->lines = g_ptr_array_new_with_free_func(line_free);
	lrc->tags = g_hash_table_new_full(g_str_hash, g_str_equal, g_free,
					  g_free);
	if (!text)
		return lrc;
	untimed = g_ptr_array_new_with_free_func(line_free);
	raw_lines = g_strsplit(text, "\n", -1);
	for (i = 0; raw_lines[i]; i++)
	{
		gchar *line = raw_lines[i];
		gsize len = strlen(line);

		if (len > 0 && line[len - 1] == '\r')
			line[len - 1] = '\0';
		parse_line(line, lrc, untimed, &order);
	}
	g_strfreev(raw_lines);
	lrc->timed = lrc->lines->len > 0;
	if (lrc->timed)
		g_ptr_array_sort(lrc->lines, line_compare);
	else
	{
		g_ptr_array_free(lrc->lines, TRUE);
		lrc->lines = untimed;
		untimed = NULL;
	}
	if (untimed)
		g_ptr_array_free(untimed, TRUE);
	return lrc;
}

CvrLrc *cvr_lrc_parse_file(const gchar *path)
{
	gchar *contents = NULL;
	gsize length = 0;
	CvrLrc *lrc;

	if (!path || !g_file_test(path, G_FILE_TEST_IS_REGULAR))
		return NULL;
	if (!g_file_get_contents(path, &contents, &length, NULL))
		return NULL;
	if (!g_utf8_validate(contents, (gssize) length, NULL))
	{
		gchar *converted = g_convert(contents, (gssize) length,
					     "UTF-8", "ISO-8859-1", NULL, NULL,
					     NULL);
		g_free(contents);
		contents = converted;
	}
	lrc = cvr_lrc_parse(contents ? contents : "");
	g_free(contents);
	return lrc;
}

void cvr_lrc_free(CvrLrc *lrc)
{
	if (!lrc)
		return;
	g_ptr_array_free(lrc->lines, TRUE);
	g_hash_table_destroy(lrc->tags);
	g_free(lrc);
}

gint cvr_lrc_active_line(const CvrLrc *lrc, gint64 position_ms)
{
	gint i, active = -1;
	gint64 adjusted;

	if (!lrc || !lrc->timed || lrc->lines->len == 0)
		return -1;
	adjusted = position_ms + lrc->offset_ms;
	for (i = 0; i < (gint) lrc->lines->len; i++)
	{
		CvrLrcLine *line = g_ptr_array_index(lrc->lines, i);

		if (line->time_ms > adjusted)
			break;
		active = i;
	}
	return active;
}
