#ifndef CVR_METADATA_H
#define CVR_METADATA_H

#include <glib.h>

typedef struct
{
	gchar *title;
	gchar *artist;
	gchar *album;
	gchar *track;
	gchar *year;
	gchar *album_artist;
	gchar *disc;
	gchar *composer;
	GBytes *cover;
} CvrTrackInfo;

CvrTrackInfo *cvr_track_info_new(void);
void cvr_track_info_free(CvrTrackInfo *info);
CvrTrackInfo *cvr_track_info_from_file(const gchar *filename);
CvrTrackInfo *cvr_track_info_from_title(const gchar *title);

gboolean cvr_id3_parse(const guint8 *data, gsize len, CvrTrackInfo *info);
gboolean cvr_ogg_parse(const guint8 *data, gsize len, CvrTrackInfo *info);
gboolean cvr_flac_parse(const guint8 *data, gsize len, CvrTrackInfo *info);

#endif
