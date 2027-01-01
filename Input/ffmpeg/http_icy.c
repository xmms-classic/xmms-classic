#include "http_internal.h"

void http_icy_reset(FfHttpStream *stream)
{
	g_clear_pointer(&stream->icy_name, g_free);
	stream->icy_seen = FALSE;
	stream->icy_metaint = 0;
	stream->icy_audio_left = 0;
	stream->icy_meta_len = 0;
	stream->icy_meta_pos = 0;
}

void http_icy_set_title(FfHttpStream *stream, const gchar *title)
{
	if (!title || !*title || g_strcmp0(stream->icy_title, title) == 0)
		return;
	g_free(stream->icy_title);
	stream->icy_title = g_strdup(title);
	if (stream->options.metadata_callback)
		stream->options.metadata_callback(
			stream->options.metadata_userdata, stream->icy_title);
}

gchar *http_icy_clean_text(const gchar *src, gsize length)
{
	gchar *raw = g_strndup(src, length);

	for (gsize i = 0; raw[i]; i++)
		if ((guchar)raw[i] < 0x20 || (guchar)raw[i] == 0x7f)
			raw[i] = ' ';
	gchar *valid = g_utf8_validate(raw, -1, NULL) ?
		g_strdup(raw) : g_utf8_make_valid(raw, -1);

	g_free(raw);
	g_strstrip(valid);
	if (strlen(valid) > ICY_TITLE_MAX)
	{
		gsize cut = ICY_TITLE_MAX;

		while (cut > 0 && ((guchar)valid[cut] & 0xc0) == 0x80)
			cut--;
		valid[cut] = '\0';
	}
	return valid;
}

static void parse_metadata(FfHttpStream *stream)
{
	gsize length = stream->icy_meta_pos;

	stream->icy_meta[length] = '\0';
	gchar *text = (gchar *)stream->icy_meta;
	gchar *end = text + length;
	gchar *cursor = text;

	while (cursor < end && *cursor)
	{
		while (cursor < end && (*cursor == ';' ||
					g_ascii_isspace(*cursor)))
			cursor++;
		if (cursor >= end || !*cursor)
			break;
		if (g_ascii_strncasecmp(cursor, "StreamTitle=", 12) == 0)
		{
			gchar *value = cursor + 12;

			if (value < end && *value == '\'')
			{
				value++;
				GString *raw = g_string_new(NULL);

				while (value < end && *value)
				{
					if (*value == '\\' && value + 1 < end &&
					    *value && (value[1] == '\'' ||
						       value[1] == '\\'))
					{
						g_string_append_c(raw, value[1]);
						value += 2;
						continue;
					}
					if (*value == '\'' &&
					    (value + 1 >= end || !value[1] ||
					     value[1] == ';'))
						break;
					g_string_append_c(raw, *value++);
				}
				gchar *title = http_icy_clean_text(raw->str,
								    raw->len);

				if (*title)
					http_icy_set_title(stream, title);
				g_free(title);
				g_string_free(raw, TRUE);
			}
			break;
		}
		gchar *delimiter = memchr(cursor, ';',
					  (gsize) (end - cursor));
		if (!delimiter)
			break;
		cursor = delimiter + 1;
	}
}

gsize http_icy_append(FfHttpStream *stream, const guint8 *src, gsize length)
{
	gsize offset = 0;

	while (offset < length)
	{
		if (stream->icy_meta_len > 0)
		{
			gsize left = stream->icy_meta_len -
				stream->icy_meta_pos;
			gsize take = MIN(left, length - offset);

			memcpy(stream->icy_meta + stream->icy_meta_pos,
			       src + offset, take);
			stream->icy_meta_pos += take;
			offset += take;
			if (stream->icy_meta_pos == stream->icy_meta_len)
			{
				parse_metadata(stream);
				stream->icy_meta_len = 0;
				stream->icy_meta_pos = 0;
			}
			continue;
		}
		if (stream->icy_metaint > 0 && stream->icy_audio_left == 0)
		{
			guint8 count = src[offset++];

			stream->icy_audio_left =
				(guint64)stream->icy_metaint;
			gsize meta_len = (gsize)count * 16;

			if (meta_len > 0)
				stream->icy_meta_len = meta_len;
			continue;
		}
		gsize space = http_buffer_space(stream);

		if (space == 0)
			break;
		gsize take = length - offset;

		if (stream->icy_metaint > 0)
			take = MIN(take, (gsize)MIN(stream->icy_audio_left,
						    (guint64)G_MAXSIZE));
		take = MIN(take, space);
		if (take == 0)
			break;
		memcpy(stream->buffer + stream->end, src + offset, take);
		stream->end += take;
		if (stream->icy_metaint > 0)
			stream->icy_audio_left -= take;
		offset += take;
	}
	return offset;
}
