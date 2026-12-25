#ifndef XMMS_INPUT_TAGS_H
#define XMMS_INPUT_TAGS_H

#include <string.h>
#include "libxmms/titlestring.h"
#include "xmms/plugin.h"

/* Borrowed strings. Use NULL and zero for missing tags. */
typedef struct
{
	gchar *artist, *title, *album;
	gint track, year;
	gchar *date, *genre, *comment;
	gchar *album_artist, *composer;
	gint disc;
} InputTags;

static inline gchar *input_tags_title_format(const InputTags *tags,
					     const gchar *filename,
					     const gchar *format)
{
	g_autofree gchar *name = g_path_get_basename(filename);
	const gchar *slash = strrchr(filename, G_DIR_SEPARATOR);
	g_autofree gchar *path = slash ? g_strndup(filename, slash + 1 - filename) : NULL;
	gchar *dot = strrchr(name, '.');
	TitleInput input = {
		.__size = XMMS_TITLEINPUT_SIZE,
		.__version = XMMS_TITLEINPUT_VERSION,
		.performer = tags->artist,
		.track_name = tags->title,
		.album_name = tags->album,
		.track_number = tags->track,
		.year = tags->year,
		.date = tags->date,
		.genre = tags->genre,
		.comment = tags->comment,
		.file_name = name,
		.file_path = path,
		.file_ext = dot && dot != name ? dot + 1 : NULL,
	};
	gchar *title = xmms_get_titlestring(
		format ? (gchar *) format : xmms_get_gentitle_format(), &input);

	return title ? title : g_strdup(name);
}

static inline gchar *input_tags_title(const InputTags *tags, const gchar *filename)
{
	return input_tags_title_format(tags, filename, NULL);
}

#endif
