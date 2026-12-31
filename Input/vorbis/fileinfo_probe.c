#include "fileinfo_probe.h"

#include <pthread.h>
#include <stdio.h>
#include <sys/stat.h>
#include <ogg/ogg.h>
#include <vorbis/codec.h>

#include "editor.h"
#include "libxmms/charset.h"
#include "vcedit.h"

pthread_mutex_t vf_mutex = PTHREAD_MUTEX_INITIALIZER;

static gchar *get_comment(vorbis_comment *vc, const gchar *label)
{
	gchar *tag;

	if (vc && (tag = vorbis_comment_query(vc, (char *) label, 0)) != NULL)
		return xmms_charset_from_utf8(tag);
	return g_strdup("");
}

static gint64 ogg_last_granule(FILE *fh)
{
	ogg_sync_state oy;
	ogg_int64_t granule = -1;

	if (fseek(fh, 0, SEEK_SET) != 0)
		return -1;
	ogg_sync_init(&oy);
	for (;;)
	{
		char *buffer = ogg_sync_buffer(&oy, 4096);
		size_t bytes = fread(buffer, 1, 4096, fh);
		ogg_sync_wrote(&oy, bytes);
		ogg_page page;
		int result;

		while ((result = ogg_sync_pageout(&oy, &page)) == 1)
		{
			gint64 value = ogg_page_granulepos(&page);

			if (value >= 0)
				granule = value;
		}
		if (bytes < 4096)
			break;
	}
	ogg_sync_clear(&oy);
	return granule;
}

gboolean vorbis_editor_claim(const char *filename)
{
	if (!filename || g_uri_peek_scheme(filename))
		return FALSE;
	FILE *fh = fopen(filename, "rb");

	if (!fh)
		return FALSE;
	vcedit_state *state = vcedit_new_state();
	gboolean claimed = vcedit_open(state, fh) == 0;

	vorbis_info_clear(&state->vi);
	vcedit_clear(state);
	fclose(fh);
	return claimed;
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
	vorbis_info *vi;
	vorbis_comment *comment = NULL;
	const gchar *vendor = "N/A";
	FILE *fh;
	struct stat st;
	gint64 filesize = 0, duration_ms = 0;
	gint bitrate = 0, avgbitrate = 0, rate = 0, channels = 0;

	if (g_cancellable_is_cancelled(cancel))
		return NULL;
	fh = fopen(filename, "rb");
	if (!fh)
		return NULL;
	if (fstat(fileno(fh), &st) == 0 && st.st_size > 0)
		filesize = st.st_size;
	result = g_new0(VorbisFileInfoResult, 1);
	vcedit_state *state = vcedit_new_state();

	pthread_mutex_lock(&vf_mutex);
	if (vcedit_open(state, fh) != 0)
	{
		pthread_mutex_unlock(&vf_mutex);
		vorbis_info_clear(&state->vi);
		vcedit_clear(state);
		fclose(fh);
		g_free(result);
		return NULL;
	}
	comment = vcedit_comments(state);
	if (comment && comment->vendor)
		vendor = comment->vendor;
	vi = &state->vi;
	bitrate = vi->bitrate_nominal / 1000;
	rate = vi->rate;
	channels = vi->channels;
	gint64 granule = ogg_last_granule(fh);

	if (granule > 0 && rate > 0)
		duration_ms = granule * 1000 / rate;
	if (duration_ms > 0 && filesize > 0)
		avgbitrate = (gint) (filesize * 8 * 1000 / duration_ms);
	result->vendor = g_strdup(vendor);
	result->bitrate = bitrate;
	result->avgbitrate = avgbitrate;
	result->rate = rate;
	result->channels = channels;
	result->minutes = duration_ms / 60000;
	result->seconds = (duration_ms / 1000) % 60;
	result->filesize = (gint) filesize;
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
	vorbis_info_clear(&state->vi);
	vcedit_clear(state);
	fclose(fh);
	pthread_mutex_unlock(&vf_mutex);
	if (g_cancellable_is_cancelled(cancel))
	{
		vorbis_file_info_result_free(result);
		return NULL;
	}
	return result;
}
