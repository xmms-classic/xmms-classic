#include "fileinfo_probe.h"

#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/stat.h>
#include <ogg/ogg.h>
#include <vorbis/codec.h>

#include "editor.h"
#include "libxmms/charset.h"
#include "vcedit.h"

#define OGG_SCAN_CHUNK 4096
#define OGG_TAIL_WINDOW (128 * 1024)

pthread_mutex_t vf_mutex = PTHREAD_MUTEX_INITIALIZER;

static gchar *get_comment(vorbis_comment *vc, const gchar *label)
{
	gchar *tag;

	if (vc && (tag = vorbis_comment_query(vc, (char *) label, 0)) != NULL)
		return xmms_charset_from_utf8(tag);
	return g_strdup("");
}

static gboolean ogg_scan_granule(FILE *fh, long serial, GCancellable *cancel,
				 gint64 *granule)
{
	ogg_sync_state oy;
	gint64 last = -1;
	gboolean cancelled = FALSE;

	ogg_sync_init(&oy);
	for (;;)
	{
		if (g_cancellable_is_cancelled(cancel))
		{
			cancelled = TRUE;
			break;
		}
		char *buffer = ogg_sync_buffer(&oy, OGG_SCAN_CHUNK);
		size_t bytes = fread(buffer, 1, OGG_SCAN_CHUNK, fh);

		if (bytes == 0)
			break;
		ogg_sync_wrote(&oy, bytes);
		ogg_page page;
		int result;

		while ((result = ogg_sync_pageout(&oy, &page)) == 1)
		{
			if (ogg_page_serialno(&page) != serial)
				continue;
			gint64 value = ogg_page_granulepos(&page);

			if (value >= 0)
				last = value;
		}
		if (bytes < OGG_SCAN_CHUNK)
			break;
	}
	ogg_sync_clear(&oy);
	if (cancelled)
		return FALSE;
	*granule = last;
	return TRUE;
}

static gboolean ogg_last_granule(FILE *fh, long serial, gint64 filesize,
				 gboolean seekable, GCancellable *cancel,
				 gint64 *granule)
{
	if (g_cancellable_is_cancelled(cancel))
		return FALSE;
	if (seekable && filesize > OGG_TAIL_WINDOW &&
	    filesize - OGG_TAIL_WINDOW <= LONG_MAX)
	{
		gint64 offset = filesize - OGG_TAIL_WINDOW;
		gint64 tail = -1;

		if (fseek(fh, (long) offset, SEEK_SET) == 0)
		{
			clearerr(fh);
			if (!ogg_scan_granule(fh, serial, cancel, &tail))
				return FALSE;
			if (tail >= 0)
			{
				*granule = tail;
				return TRUE;
			}
		}
	}
	if (fseek(fh, 0, SEEK_SET) != 0)
		return FALSE;
	clearerr(fh);
	return ogg_scan_granule(fh, serial, cancel, granule);
}

static gint64 granule_duration_ms(gint64 granule, gint rate)
{
	if (granule <= 0 || rate <= 0)
		return 0;
	gint64 seconds = granule / rate;
	gint64 remainder = granule % rate;

	if (seconds > (G_MAXINT64 - 1000) / 1000)
		return 0;
	gint64 duration_ms = seconds * 1000 + (remainder * 1000) / rate;

	if (duration_ms <= 0 || duration_ms / 60000 > G_MAXINT)
		return 0;
	return duration_ms;
}

static gint average_bitrate(gint64 filesize, gint64 duration_ms)
{
	if (filesize <= 0 || duration_ms <= 0)
		return 0;
	gint64 whole = filesize / duration_ms;
	gint64 remainder = filesize % duration_ms;

	if (whole > G_MAXINT / 8000)
		return 0;
	gint64 value = whole * 8000 +
		(remainder * 8000) / duration_ms;

	if (value <= 0 || value > G_MAXINT)
		return 0;
	return (gint) value;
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
	struct stat st = { 0 };
	gint64 filesize = 0, duration_ms = 0, granule = -1;
	gboolean seekable = FALSE, scan_complete = FALSE;
	gint bitrate = 0, avgbitrate = 0, rate = 0, channels = 0;

	if (g_cancellable_is_cancelled(cancel))
		return NULL;
	fh = fopen(filename, "rb");
	if (!fh)
		return NULL;
	if (fstat(fileno(fh), &st) == 0 && st.st_size > 0)
	{
		filesize = st.st_size;
		seekable = S_ISREG(st.st_mode);
	}
	result = g_new0(VorbisFileInfoResult, 1);
	vcedit_state *state = vcedit_new_state();

	pthread_mutex_lock(&vf_mutex);
	if (vcedit_open(state, fh) != 0)
	{
		pthread_mutex_unlock(&vf_mutex);
		vcedit_clear(state);
		fclose(fh);
		g_free(result);
		return NULL;
	}
	comment = vcedit_comments(state);
	if (comment && comment->vendor)
		vendor = comment->vendor;
	vi = &state->vi;
	if (vi->bitrate_nominal > 0 &&
	    vi->bitrate_nominal / 1000 <= G_MAXINT)
		bitrate = (gint) (vi->bitrate_nominal / 1000);
	if (vi->rate > 0 && vi->rate <= G_MAXINT)
		rate = (gint) vi->rate;
	channels = vi->channels;
	scan_complete = ogg_last_granule(fh, state->serial, filesize,
					 seekable, cancel, &granule);
	if (scan_complete)
	{
		duration_ms = granule_duration_ms(granule, rate);
		avgbitrate = average_bitrate(filesize, duration_ms);
	}
	result->vendor = g_strdup(vendor);
	result->bitrate = bitrate;
	result->avgbitrate = avgbitrate;
	result->rate = rate;
	result->channels = channels;
	result->minutes = (gint) (duration_ms / 60000);
	result->seconds = (gint) ((duration_ms / 1000) % 60);
	if (filesize > 0 && filesize <= G_MAXINT)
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
	vcedit_clear(state);
	fclose(fh);
	pthread_mutex_unlock(&vf_mutex);
	if (!scan_complete || g_cancellable_is_cancelled(cancel))
	{
		vorbis_file_info_result_free(result);
		return NULL;
	}
	return result;
}
