#include "fileinfo_probe.h"

#include <pthread.h>
#include <stdio.h>
#include <ogg/ogg.h>
#include <vorbis/codec.h>
#include <vorbis/vorbisfile.h>

#include "libxmms/charset.h"

extern pthread_mutex_t vf_mutex;

static gchar *get_comment(vorbis_comment *vc, const gchar *label)
{
	gchar *tag;

	if (vc && (tag = vorbis_comment_query(vc, (char *) label, 0)) != NULL)
		return xmms_charset_from_utf8(tag);
	return g_strdup("");
}

void vorbis_file_info_result_free(gpointer data)
{
	VorbisFileInfoResult *result = data;

	if (!result)
		return;
	g_free(result->vendor);
	g_free(result->track_name);
	g_free(result->performer);
	g_free(result->album_name);
	g_free(result->track_number);
	g_free(result->genre);
	g_free(result->date);
	g_free(result->user_comment);
	g_free(result->location);
	g_free(result->description);
	g_free(result->version);
	g_free(result->isrc);
	g_free(result->organization);
	g_free(result->copyright);
	g_free(result->rg_track_gain);
	g_free(result->rg_album_gain);
	g_free(result->rg_track_peak);
	g_free(result->rg_album_peak);
	g_free(result);
}

VorbisFileInfoResult *vorbis_file_info_probe(const char *filename,
					     GCancellable *cancel)
{
	VorbisFileInfoResult *result;
	OggVorbis_File vf;
	vorbis_info *vi;
	vorbis_comment *comment = NULL;
	const gchar *vendor = "N/A";
	FILE *fh;
	gint time, bitrate = 0, avgbitrate = 0, rate = 0, channels = 0;
	gboolean clear_vf = FALSE;

	if (g_cancellable_is_cancelled(cancel))
		return NULL;
	fh = fopen(filename, "rb");
	if (!fh)
		return NULL;
	result = g_new0(VorbisFileInfoResult, 1);
	pthread_mutex_lock(&vf_mutex);
	if (ov_open(fh, &vf, NULL, 0) != 0)
	{
		fclose(fh);
		pthread_mutex_unlock(&vf_mutex);
		g_free(result);
		return NULL;
	}
	comment = ov_comment(&vf, -1);
	if (comment && comment->vendor)
		vendor = comment->vendor;
	if ((vi = ov_info(&vf, 0)) != NULL)
	{
		bitrate = vi->bitrate_nominal / 1000;
		avgbitrate = ov_bitrate(&vf, -1);
		if (avgbitrate == OV_EINVAL || avgbitrate == OV_FALSE)
			avgbitrate = 0;
		rate = vi->rate;
		channels = vi->channels;
		clear_vf = TRUE;
	}
	time = ov_time_total(&vf, -1);
	fseek(fh, 0, SEEK_END);
	result->vendor = g_strdup(vendor);
	result->bitrate = bitrate;
	result->avgbitrate = avgbitrate;
	result->rate = rate;
	result->channels = channels;
	result->minutes = time / 60;
	result->seconds = time % 60;
	result->filesize = ftell(fh);
	result->track_name = get_comment(comment, "title");
	result->performer = get_comment(comment, "artist");
	result->album_name = get_comment(comment, "album");
	result->track_number = get_comment(comment, "tracknumber");
	result->genre = get_comment(comment, "genre");
	result->date = get_comment(comment, "date");
	result->user_comment = get_comment(comment, "comment");
	if (*result->user_comment == '\0')
	{
		g_free(result->user_comment);
		result->user_comment = get_comment(comment, "description");
	}
	result->location = get_comment(comment, "location");
	result->description = get_comment(comment, "description");
	result->version = get_comment(comment, "version");
	result->isrc = get_comment(comment, "isrc");
	result->organization = get_comment(comment, "organization");
	result->copyright = get_comment(comment, "copyright");
	result->rg_track_gain = get_comment(comment, "replaygain_track_gain");
	if (*result->rg_track_gain == '\0')
	{
		g_free(result->rg_track_gain);
		result->rg_track_gain = get_comment(comment, "rg_radio");
	}
	result->rg_album_gain = get_comment(comment, "replaygain_album_gain");
	if (*result->rg_album_gain == '\0')
	{
		g_free(result->rg_album_gain);
		result->rg_album_gain = get_comment(comment, "rg_audiophile");
	}
	result->rg_track_peak = get_comment(comment, "replaygain_track_peak");
	if (*result->rg_track_peak == '\0')
	{
		g_free(result->rg_track_peak);
		result->rg_track_peak = get_comment(comment, "rg_peak");
	}
	result->rg_album_peak = get_comment(comment, "replaygain_album_peak");
	if (clear_vf)
		ov_clear(&vf);
	else
		fclose(fh);
	pthread_mutex_unlock(&vf_mutex);
	if (g_cancellable_is_cancelled(cancel))
	{
		vorbis_file_info_result_free(result);
		return NULL;
	}
	return result;
}
