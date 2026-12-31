#include "id3-preference.h"

#include <string.h>
#include "../ffmpeg/tags.h"
#include "../id3-edit.h"
#include "id3-genres.h"

int ffaudio_id3_parse_genre(const char *text)
{
	g_autofree gchar *trimmed = g_strdup(text ? text : "");

	g_strstrip(trimmed);
	if (!*trimmed)
		return -1;
	const gchar *start = trimmed;
	if (*start == '(')
		start++;
	gchar *end = NULL;
	gint64 number = g_ascii_strtoll(start, &end, 10);

	if (end != start && (*end == '\0' || *end == ')'))
	{
		if (number < 0 || number > 255)
			return -3;
		return (int) number;
	}
	for (guint i = 0; i < G_N_ELEMENTS(id3_genre_names); i++)
		if (g_ascii_strcasecmp(trimmed, id3_genre_names[i]) == 0)
			return (int) i;
	return -3;
}

void ffaudio_apply_id3_preference(const char *path, FfInput *input,
				  const FfAudioConfig *config)
{
	if (!config->disable_id3v2 || !path || !input || !input->format ||
	    !input->format->iformat ||
	    g_strcmp0(input->format->iformat->name, "mp3") != 0)
		return;
	Id3V1Tag tag;

	if (!id3_edit_v1_read(path, &tag))
	{
		ff_tags_clear(&input->tags);
		return;
	}
	ff_tags_clear(&input->tags);
	input->tags.title = tag.title;
	tag.title = NULL;
	input->tags.artist = tag.artist;
	tag.artist = NULL;
	input->tags.album = tag.album;
	tag.album = NULL;
	input->tags.comment = tag.comment;
	tag.comment = NULL;
	input->tags.date = tag.year;
	tag.year = NULL;
	if (input->tags.date)
	{
		gint64 year = g_ascii_strtoll(input->tags.date, NULL, 10);
		if (year > 0 && year <= G_MAXINT)
			input->tags.year = (gint) year;
	}
	input->tags.track = tag.track;
	if (tag.genre >= 0 && tag.genre < (gint) G_N_ELEMENTS(id3_genre_names))
		input->tags.genre = g_strdup(id3_genre_names[tag.genre]);
	id3_edit_v1_tag_clear(&tag);
}
