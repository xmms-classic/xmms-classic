#ifndef XMMS_VORBIS_FILEINFO_PROBE_H
#define XMMS_VORBIS_FILEINFO_PROBE_H

#include <gio/gio.h>
#include <glib.h>

typedef struct
{
	gchar *vendor;
	gint bitrate, avgbitrate, rate, channels;
	gint minutes, seconds, filesize;
	gchar *track_name, *performer, *album_name, *track_number;
	gchar *genre, *date, *user_comment;
	gchar *location, *description, *version, *isrc;
	gchar *organization, *copyright;
	gchar *rg_track_gain, *rg_album_gain, *rg_track_peak, *rg_album_peak;
} VorbisFileInfoResult;

VorbisFileInfoResult *vorbis_file_info_probe(const char *filename,
					     GCancellable *cancel);
void vorbis_file_info_result_free(gpointer data);

#endif
