#include "plugin-utils.h"

#include <gtk/gtk.h>
#include <libavutil/avutil.h>
#include <libavutil/common.h>
#include <math.h>
#include "config.h"
#include "../ffmpeg/probe.h"
#include "xmms/playlist.h"
#include "xmms/playlist_notify.h"

#define FFAUDIO_DESCRIPTION "FFmpeg Audio Player"

static GMutex stream_title_lock;
static gchar *stream_title;
static gboolean stream_title_pending;

void ffaudio_config_init_plugin(void)
{
	ff_audio_config_migrate();
}

void ffaudio_about(void)
{
	g_autofree char *version = g_strdup_printf("FFmpeg %s", av_version_info());

	gtk_show_about_dialog(NULL, "program-name", FFAUDIO_DESCRIPTION,
			      "version", version, NULL);
}

void ffaudio_quantize(const float *src, gint16 *dst, int count)
{
	for (int i = 0; i < count; i++)
		dst[i] = av_clip_int16(lrintf(src[i] * 32768.0f));
}

void ffaudio_apply_replaygain(const FfReplayGainParams *params,
			      const FfPcm *pcm)
{
	int count = pcm->frames * pcm->channels;

	if (!params->active || count < 1)
		return;
	/* Applied exactly once per decoded chunk, before EQ and before
	 * the output quantization, so gain is never doubled. */
	if (pcm->fsamples)
		ff_replaygain_apply_float(params, pcm->fsamples, count);
	else
		ff_replaygain_apply(params, pcm->samples, count);
}

void ffaudio_metadata_handler(gpointer user_data, const gchar *title)
{
	(void)user_data;
	if (!title || !*title)
		return;
	g_mutex_lock(&stream_title_lock);
	g_free(stream_title);
	stream_title = g_strdup(title);
	stream_title_pending = TRUE;
	g_mutex_unlock(&stream_title_lock);
}

gchar *ffaudio_take_stream_title(void)
{
	gchar *title = NULL;

	g_mutex_lock(&stream_title_lock);
	if (stream_title_pending)
	{
		title = g_steal_pointer(&stream_title);
		stream_title_pending = FALSE;
	}
	g_mutex_unlock(&stream_title_lock);
	return title;
}

void ffaudio_clear_stream_title(void)
{
	g_mutex_lock(&stream_title_lock);
	g_clear_pointer(&stream_title, g_free);
	stream_title_pending = FALSE;
	g_mutex_unlock(&stream_title_lock);
}

void ffaudio_apply_stream_title(const FfInput *source,
				PlaybackIdentity identity)
{
	gchar *title;

	if (!source)
		return;
	title = ffaudio_take_stream_title();
	if (!title)
		return;
	playlist_set_info_identity(identity, title,
				   ff_metadata_duration_int(source->duration_ms),
				   ff_metadata_bitrate_int(source->bitrate_bps),
				   source->sample_rate, source->channels);
	g_free(title);
}
