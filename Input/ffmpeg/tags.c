#include "tags.h"

#include <string.h>

static const char *const album_artist_keys[] = {
	"album_artist", "albumartist", "aart", "wm/albumartist", NULL
};
static const char *const artist_keys[] = { "artist", "author", NULL };
static const char *const title_keys[] = { "title", "wm/title", NULL };
static const char *const album_keys[] = {
	"album", "wm/albumtitle", NULL
};
static const char *const date_keys[] = {
	"date", "year", "wm/year", NULL
};
static const char *const genre_keys[] = { "genre", "wm/genre", NULL };
static const char *const comment_keys[] = {
	"comment", "description", NULL
};
static const char *const track_keys[] = {
	"track", "wm/tracknumber", "wm/track", NULL
};
static const char *const disc_keys[] = {
	"disc", "discnumber", "disk", "wm/partofset", NULL
};
static const char *const composer_keys[] = {
	"composer", "wm/composer", "©wrt", NULL
};

static gchar *copy_value(const char *value)
{
	if (g_utf8_validate(value, -1, NULL))
		return g_strdup(value);
	return g_utf8_make_valid(value, -1);
}

static gchar *tag_string(AVFormatContext *format, AVStream *stream,
			 const char *const *keys)
{
	const AVDictionary *dicts[2] = {
		format->metadata,
		stream ? stream->metadata : NULL
	};

	for (const char *const *key = keys; *key; key++)
		for (int i = 0; i < 2; i++)
		{
			AVDictionaryEntry *entry =
				av_dict_get(dicts[i], *key, NULL, 0);

			if (entry && entry->value && *entry->value)
				return copy_value(entry->value);
		}
	return NULL;
}

static gint tag_number(const gchar *value)
{
	gint64 number = value ? g_ascii_strtoll(value, NULL, 10) : 0;

	return number > 0 && number <= G_MAXINT ? (gint) number : 0;
}

void ff_tags_read(AVFormatContext *format, AVStream *stream, InputTags *tags)
{
	g_autofree gchar *track = NULL;
	g_autofree gchar *disc = NULL;

	memset(tags, 0, sizeof *tags);
	tags->album_artist = tag_string(format, stream, album_artist_keys);
	tags->artist = tag_string(format, stream, artist_keys);
	if (!tags->artist)
		tags->artist = g_strdup(tags->album_artist);
	tags->title = tag_string(format, stream, title_keys);
	tags->album = tag_string(format, stream, album_keys);
	tags->date = tag_string(format, stream, date_keys);
	tags->genre = tag_string(format, stream, genre_keys);
	tags->comment = tag_string(format, stream, comment_keys);
	tags->composer = tag_string(format, stream, composer_keys);
	tags->year = tag_number(tags->date);
	track = tag_string(format, stream, track_keys);
	disc = tag_string(format, stream, disc_keys);
	tags->track = tag_number(track);
	tags->disc = tag_number(disc);
}

void ff_tags_clear(InputTags *tags)
{
	g_free(tags->artist);
	g_free(tags->title);
	g_free(tags->album);
	g_free(tags->date);
	g_free(tags->genre);
	g_free(tags->comment);
	g_free(tags->album_artist);
	g_free(tags->composer);
	tags->artist = NULL;
	tags->title = NULL;
	tags->album = NULL;
	tags->date = NULL;
	tags->genre = NULL;
	tags->comment = NULL;
	tags->album_artist = NULL;
	tags->composer = NULL;
	tags->track = 0;
	tags->disc = 0;
	tags->year = 0;
}
