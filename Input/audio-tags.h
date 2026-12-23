#ifndef XMMS_INPUT_AUDIO_TAGS_H
#define XMMS_INPUT_AUDIO_TAGS_H

#include <glib.h>

typedef struct
{
	gchar *artist, *title, *album;
	gint track, year;
	gchar *date, *genre, *comment;
} AudioTags;

gboolean audio_tags_read_local(const gchar *path, AudioTags *tags);
void audio_tags_clear(AudioTags *tags);
gboolean audio_tags_provider_available(void);

#endif
