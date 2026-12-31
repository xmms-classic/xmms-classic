#ifndef XMMS_INPUT_ID3_EDIT_H
#define XMMS_INPUT_ID3_EDIT_H

#include <glib.h>

#define ID3_EDIT_GENRE_UNCHANGED (-2)

typedef struct
{
	const char *title;
	const char *artist;
	const char *album;
	const char *comment;
	const char *year;
	const char *track;
	int genre;
} Id3EditFields;

typedef struct
{
	gchar *title;
	gchar *artist;
	gchar *album;
	gchar *comment;
	gchar *year;
	gint track;
	gint genre;
} Id3V1Tag;

gboolean id3_edit_v2_write(const char *filename, const Id3EditFields *fields,
			   gboolean *found, char **error);
char *id3_edit_v1_write(const char *filename, const Id3EditFields *fields);
char *id3_edit_v1_remove(const char *filename);
gboolean id3_edit_v1_read(const char *filename, Id3V1Tag *tag);
void id3_edit_v1_tag_clear(Id3V1Tag *tag);
gboolean id3_edit_v1_fits(const char *text, size_t length);
gboolean id3_edit_txxx_comment(const guint8 *payload, size_t size);
char *id3_edit_save(const char *filename, const Id3EditFields *fields,
		    gboolean use_id3v2);

#endif
