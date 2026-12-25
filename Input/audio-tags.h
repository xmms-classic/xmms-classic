#ifndef XMMS_INPUT_AUDIO_TAGS_H
#define XMMS_INPUT_AUDIO_TAGS_H

#include <glib.h>

typedef struct
{
	gchar *artist, *title, *album;
	gint track, year;
	gchar *date, *genre, *comment;
	gchar *album_artist, *composer;
	gint disc;
} AudioTags;

gboolean audio_tags_read_local(const gchar *path, AudioTags *tags);
void audio_tags_clear(AudioTags *tags);
gboolean audio_tags_provider_available(void);

#define AUDIO_ARTWORK_MAX_BYTES (4U * 1024U * 1024U)
#define AUDIO_ARTWORK_MAX_PIXELS (4096U * 4096U)

typedef struct
{
	GBytes *bytes;
	guint width, height;
} AudioArtwork;

gboolean audio_artwork_read_local(const gchar *path, guint max_bytes,
				  guint max_pixels, AudioArtwork *artwork);
void audio_artwork_clear(AudioArtwork *artwork);
gboolean audio_artwork_provider_available(void);

#endif
