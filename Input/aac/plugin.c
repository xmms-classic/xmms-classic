#include <gtk/gtk.h>
#include "policy.h"
#include "../ffmpeg/decoder.h"
#include "../file-info.h"
#include "xmms/playlist.h"
#include "xmms/playlist_notify.h"

#define AAC_DESCRIPTION "AAC/MP4 Audio Player"

static InputPlugin plugin;
static GMutex lock;
static GCond changed;
static GThread *worker;
static FfCancel cancel;
static FfInput *source;
static gboolean ready, playing, paused, eof, output_error;
static int seek_ms;

static void aac_about(void)
{
	g_autofree char *version = g_strdup_printf("FFmpeg %s", av_version_info());

	gtk_show_about_dialog(NULL, "program-name", AAC_DESCRIPTION,
			      "version", version, NULL);
}

static int aac_claim(char *path)
{
	FfInput *input;

	if (ff_input_open(path, &aac_policy, NULL, &input) < 0)
		return FALSE;
	ff_input_close(input);
	return TRUE;
}

static void aac_song_info(char *path, char **title, int *length)
{
	FfInput *input;

	*title = NULL;
	*length = -1;
	if (ff_input_open(path, &aac_policy, NULL, &input) < 0)
		return;
	*title = input_tags_title(&input->tags, path);
	*length = MIN(input->duration_ms, G_MAXINT);
	ff_input_close(input);
}

typedef struct
{
	FfInput *input;
} AacFileInfoResult;

static gpointer aac_file_info_probe(gpointer data, GCancellable *cancel)
{
	const char *path = data;
	FfInput *input;
	AacFileInfoResult *result;

	if (g_cancellable_is_cancelled(cancel))
		return NULL;
	if (ff_input_open(path, &aac_policy, NULL, &input) < 0)
		return NULL;
	if (g_cancellable_is_cancelled(cancel))
	{
		ff_input_close(input);
		return NULL;
	}
	result = g_new0(AacFileInfoResult, 1);
	result->input = input;
	return result;
}

static void aac_file_info_apply(gpointer data, CodecFileInfo *info)
{
	AacFileInfoResult *result = data;

	if (!result || !result->input)
		return;
	*info = (CodecFileInfo) {
		.tags = &result->input->tags,
		.duration_ms = result->input->duration_ms,
		.bitrate_bps = result->input->bitrate_bps,
		.sample_rate = result->input->sample_rate,
		.channels = result->input->channels,
	};
}

static void aac_file_info_free(gpointer data)
{
	AacFileInfoResult *result = data;

	if (!result)
		return;
	if (result->input)
		ff_input_close(result->input);
	g_free(result);
}

static void aac_file_info_box(char *path)
{
	const CodecFileInfo pending = { .duration_ms = -1, .bitrate_bps = -1 };

	codec_file_info_box_async(path, aac_file_info_probe, g_strdup(path),
				  g_free, aac_file_info_apply,
				  aac_file_info_free, &pending);
}

/* Serialize each visualization/write pair with pause and seek requests. */
static void aac_write(const FfPcm *pcm)
{
	OutputPlugin *out = plugin.output;
	int stride = pcm->channels * sizeof(gint16);
	int bytes = ff_pcm_bytes(pcm);
	int offset = 0;

	while (playing && seek_ms < 0 && offset < bytes)
	{
		if (paused)
		{
			g_cond_wait(&changed, &lock);
			continue;
		}
		int space = out->buffer_free();
		if (space < stride)
		{
			g_cond_wait_until(&changed, &lock, g_get_monotonic_time() + 10000);
			continue;
		}
		int size = MIN(bytes - offset, MIN(space, 512 * stride));
		void *data = (guint8 *)pcm->samples + offset;

		size -= size % stride;
		plugin.add_vis_pcm(out->written_time(), FMT_S16_NE, pcm->channels, size, data);
		out->write_audio(data, size);
		offset += size;
	}
}

/* Keep the decoder available while Output drains, including for seeks at EOF. */
static void aac_decode(FfDecoder *decoder)
{
	while (playing)
	{
		FfPcm pcm;
		int ret;

		if (seek_ms >= 0)
		{
			int target = seek_ms;

			g_mutex_unlock(&lock);
			ret = ff_decoder_seek(decoder, target);
			g_mutex_lock(&lock);
			if (!playing || seek_ms != target)
				continue;
			seek_ms = -1;
			if (ret == 0)
			{
				plugin.output->flush(target);
				eof = FALSE;
			}
			continue;
		}
		if (paused || eof)
		{
			g_cond_wait(&changed, &lock);
			continue;
		}
		g_mutex_unlock(&lock);
		ret = ff_decoder_read(decoder, &pcm);
		g_mutex_lock(&lock);
		if (!playing || seek_ms >= 0)
			continue;
		if (ret < 0 || pcm.channels != source->channels ||
		    pcm.sample_rate != source->sample_rate)
			eof = TRUE;
		else
			aac_write(&pcm);
	}
}

static gpointer aac_worker(gpointer path)
{
	FfInput *input;
	FfDecoder *decoder = NULL;

	if (ff_input_open(path, &aac_policy, &cancel, &input) == 0)
		ff_decoder_open(input->format, input->stream_index, &cancel, &decoder);

	g_mutex_lock(&lock);
	source = decoder ? input : NULL;
	ready = TRUE;
	g_cond_signal(&changed);
	while (!playing && !ff_interrupted(&cancel))
		g_cond_wait(&changed, &lock);
	aac_decode(decoder);
	g_mutex_unlock(&lock);
	ff_decoder_close(decoder);
	ff_input_close(input);
	return NULL;
}

static void aac_stop(void)
{
	g_mutex_lock(&lock);
	gboolean close_output = playing;

	playing = FALSE;
	output_error = FALSE;
	ff_cancel_request(&cancel);
	g_cond_signal(&changed);
	g_mutex_unlock(&lock);
	if (worker)
	{
		g_thread_join(worker);
		worker = NULL;
		source = NULL;
	}
	if (close_output)
		plugin.output->close_audio();
}

static void aac_play(char *path)
{
	PlaybackIdentity identity = playlist_notify_playback_identity();

	aac_stop();
	cancel = (FfCancel){ 0 };
	ready = paused = eof = FALSE;
	seek_ms = -1;
	worker = g_thread_new("aac", aac_worker, path);
	g_mutex_lock(&lock);
	while (!ready)
		g_cond_wait(&changed, &lock);
	g_mutex_unlock(&lock);

	/* Output open can display an error dialog. Keep it on the caller thread. */
	if (!source)
	{
		aac_stop();
		return;
	}
	if (!plugin.output->open_audio(FMT_S16_NE, source->sample_rate, source->channels))
	{
		aac_stop();
		output_error = TRUE;
		return;
	}
	g_autofree char *title = input_tags_title(&source->tags, path);
	playlist_set_info_identity(identity, title, MIN(source->duration_ms, G_MAXINT),
			MIN(source->bitrate_bps, G_MAXINT), source->sample_rate, source->channels);
	g_mutex_lock(&lock);
	playing = TRUE;
	g_cond_signal(&changed);
	g_mutex_unlock(&lock);
}

static void aac_pause(short value)
{
	g_mutex_lock(&lock);
	if (playing)
	{
		paused = value;
		plugin.output->pause(value);
		g_cond_signal(&changed);
	}
	g_mutex_unlock(&lock);
}

static void aac_seek(int seconds)
{
	g_mutex_lock(&lock);
	if (playing)
	{
		seek_ms = CLAMP((gint64)seconds * 1000, 0, G_MAXINT);
		g_cond_signal(&changed);
	}
	g_mutex_unlock(&lock);
}

static int aac_time(void)
{
	g_mutex_lock(&lock);
	int time = output_error ? -2 : -1;

	if (playing)
	{
		if (seek_ms >= 0)
			time = seek_ms;
		else if (!eof)
			time = plugin.output->output_time();
		else if (plugin.output->buffer_playing())
		{
			int output_time = plugin.output->output_time();
			int written_time = plugin.output->written_time();

			if (written_time <= 0 || output_time + 1 < written_time)
				time = output_time;
		}
	}
	g_mutex_unlock(&lock);
	return time;
}

static InputPlugin plugin = {
	.description = AAC_DESCRIPTION,
	.about = aac_about,
	.is_our_file = aac_claim,
	.get_song_info = aac_song_info,
	.file_info_box = aac_file_info_box,
	.play_file = aac_play,
	.stop = aac_stop,
	.cleanup = aac_stop,
	.pause = aac_pause,
	.seek = aac_seek,
	.get_time = aac_time,
};

InputPlugin *get_iplugin_info(void)
{
	return &plugin;
}
