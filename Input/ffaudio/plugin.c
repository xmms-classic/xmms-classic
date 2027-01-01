#include "config.h"
#include "metadata.h"
#include "configure.h"
#include "equalizer.h"
#include "network.h"
#include "plugin-utils.h"
#include "policy.h"
#include "replaygain.h"
#include "eq_db.h"
#include "../ffmpeg/decoder.h"
#include "../ffmpeg/stream.h"
#include "xmms/playlist.h"
#include "xmms/playlist_notify.h"
#define FFAUDIO_DESCRIPTION "FFmpeg Audio Player"
static InputPlugin plugin;
static GMutex lock;
static GCond changed;
static GThread *worker;
static FfCancel cancel;
static FfInput *source;
static gboolean opening, open_done, playing, paused, eof, output_error;
static gchar *current_path;
static gboolean output_opened, output_claimed;
static int seek_ms;
static GMutex eq_lock;
static gboolean eq_on;
static unsigned eq_generation;
static float eq_preamp;
static float eq_bands[FFAUDIO_EQ_BANDS];
static FfEqualizer equalizer;
static unsigned eq_applied_generation;
static FfReplayGainParams replaygain;
static PlaybackIdentity playback_identity;
/* Chunked writes stay within these scratch buffers. */
static gint16 ffaudio_vis_buffer[512 * 2];
static gint16 ffaudio_out_buffer[512 * 2];
static float ffaudio_eq_buffer[512 * 2];
void ffaudio_store_eq(int on, gfloat preamp_db, const gfloat *bands_db)
{
	g_mutex_lock(&eq_lock);
	eq_on = on;
	if (on)
	{
		eq_preamp = preamp_db;
		memcpy(eq_bands, bands_db, sizeof eq_bands);
	}
	eq_generation++;
	g_mutex_unlock(&eq_lock);
}
static void ffaudio_write(const FfPcm *pcm)
{
	OutputPlugin *out = plugin.output;
	int stride = pcm->channels * sizeof(gint16);
	int bytes = pcm->frames * pcm->channels * (int)sizeof(gint16);
	int offset = 0;
	if (pcm->frames < 1 || pcm->channels < 1 || pcm->channels > 2)
		return;
	ffaudio_apply_replaygain(&replaygain, pcm);
	g_mutex_lock(&eq_lock);
	gboolean eq_on_snapshot = eq_on;
	float eq_preamp_snapshot = eq_preamp;
	float eq_bands_snapshot[FFAUDIO_EQ_BANDS];
	unsigned eq_generation_snapshot = eq_generation;
	memcpy(eq_bands_snapshot, eq_bands, sizeof eq_bands_snapshot);
	g_mutex_unlock(&eq_lock);
	if (eq_generation_snapshot != eq_applied_generation ||
	    (eq_on_snapshot && equalizer.rate != pcm->sample_rate))
	{
		ff_equalizer_set(&equalizer, eq_on_snapshot, eq_preamp_snapshot,
				 eq_bands_snapshot, pcm->sample_rate);
		eq_applied_generation = eq_generation_snapshot;
	}
	else if (!eq_on_snapshot && equalizer.active)
		ff_equalizer_set(&equalizer, FALSE, 0, eq_bands_snapshot, 1);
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
			g_cond_wait_until(&changed, &lock,
					  g_get_monotonic_time() + 10000);
			continue;
		}
		int size = MIN(bytes - offset, MIN(space, 512 * stride));
		size -= size % stride;
		int frames = size / stride;
		int count = frames * pcm->channels;
		const gint16 *out_data, *vis_data;
		if (pcm->fsamples)
		{
			const float *src = pcm->fsamples + offset / sizeof(gint16);
			ffaudio_quantize(src, ffaudio_vis_buffer, count);
			vis_data = ffaudio_vis_buffer;
			if (equalizer.active && !equalizer.bypass)
			{
				memcpy(ffaudio_eq_buffer, src,
				       count * sizeof(float));
				ff_equalizer_process(&equalizer,
						     ffaudio_eq_buffer, frames,
						     pcm->channels);
				ffaudio_quantize(ffaudio_eq_buffer,
						 ffaudio_out_buffer, count);
				out_data = ffaudio_out_buffer;
			}
			else
				out_data = vis_data;
		}
		else
		{
			vis_data = (const gint16 *)((const guint8 *)pcm->samples +
						    offset);
			out_data = vis_data;
			if (equalizer.active && !equalizer.bypass)
			{
				for (int i = 0; i < count; i++)
					ffaudio_eq_buffer[i] =
						vis_data[i] / 32768.0f;
				ff_equalizer_process(&equalizer,
						     ffaudio_eq_buffer, frames,
						     pcm->channels);
				ffaudio_quantize(ffaudio_eq_buffer,
						 ffaudio_out_buffer, count);
				out_data = ffaudio_out_buffer;
			}
		}
		plugin.add_vis_pcm(out->written_time(), FMT_S16_NE,
				   pcm->channels, size, (void *)vis_data);
		out->write_audio((void *)out_data, size);
		offset += size;
	}
}
static void ffaudio_apply_stream_title(void)
{
	if (!source) return;
	gchar *title = ffaudio_take_stream_title();
	if (!title)
		return;
	playlist_set_info_identity(playback_identity, title,
				   ff_metadata_duration_int(source->duration_ms),
				   ff_metadata_bitrate_int(source->bitrate_bps),
				   source->sample_rate, source->channels);
	g_free(title);
}
static void ffaudio_decode(FfDecoder *decoder)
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
		if (!playing || seek_ms >= 0) continue;
		if (ret < 0)
		{
			eof = TRUE;
			plugin.output->buffer_free();
			plugin.output->buffer_free();
			continue;
		}
		if (pcm.channels != source->channels ||
		    pcm.sample_rate != source->sample_rate)
		{
			plugin.output->buffer_free();
			plugin.output->buffer_free();
			while (playing && seek_ms < 0 &&
			       (paused || plugin.output->buffer_playing()))
			{
				if (paused)
				{
					g_cond_wait(&changed, &lock);
					continue;
				}
				g_mutex_unlock(&lock);
				g_usleep(10000);
				g_mutex_lock(&lock);
			}
			if (!playing || seek_ms >= 0) continue;
			int output_time = plugin.output->output_time();
			if (output_time == -2)
			{
				output_error = eof = TRUE;
				playing = FALSE;
				g_cond_broadcast(&changed);
				continue;
			}
			int time = MAX(output_time, 0);
			plugin.output->close_audio();
			output_opened = plugin.output->open_audio(
				FMT_S16_NE, pcm.sample_rate, pcm.channels);
			if (!output_opened)
			{
				output_error = eof = TRUE;
				playing = FALSE;
				g_cond_broadcast(&changed);
				continue;
			}
			plugin.output->flush(time);
			source->sample_rate = pcm.sample_rate;
			source->channels = pcm.channels;
		}
		ffaudio_apply_stream_title();
		ffaudio_write(&pcm);
	}
}
typedef struct { gchar *path; gboolean network; FfAudioConfig config; } FfPlayRequest;
static gpointer ffaudio_worker(gpointer data)
{
	FfPlayRequest *request = data;
	FfInput *input = NULL;
	FfDecoder *decoder = NULL;
	int ret;
	if (request->network)
		ret = ffaudio_open_network(request->path, &request->config,
					   &cancel, ffaudio_metadata_handler,
					   NULL, &input);
	else
		ret = ff_input_open(request->path, &ffaudio_policy, &cancel,
				    &input);
	if (ret == 0)
	{
		ret = ff_decoder_open(input->format, input->stream_index,
				      &cancel, &decoder);
		if (ret < 0)
		{
			ff_input_close(input);
			input = NULL;
		}
	}
	if (request->network)
		ff_audio_config_clear(&request->config);
	g_free(request->path);
	g_free(request);
	if (!decoder)
	{
		g_mutex_lock(&lock);
		source = NULL;
		open_done = TRUE;
		g_cond_broadcast(&changed);
		g_mutex_unlock(&lock);
		return NULL;
	}
	g_mutex_lock(&lock);
	source = input;
	open_done = TRUE;
	g_cond_broadcast(&changed);
	while (!playing && !ff_interrupted(&cancel))
		g_cond_wait(&changed, &lock);
	if (playing)
		ffaudio_decode(decoder);
	g_mutex_unlock(&lock);
	ff_decoder_close(decoder);
	ff_input_close(input);
	return NULL;
}
static void ffaudio_stop(void)
{
	g_mutex_lock(&lock);
	gboolean close_output = output_opened;
	opening = playing = FALSE;
	output_error = FALSE;
	output_opened = FALSE;
	/* Let an in-flight output claim finish its unlocked work on
	 * source, input and current_path before the worker is cancelled;
	 * otherwise the worker's exit path frees input under the
	 * claimant. */
	while (output_claimed)
		g_cond_wait(&changed, &lock);
	ff_cancel_request(&cancel);
	g_cond_signal(&changed);
	/* open_done stays as the worker left it. The worker sets it TRUE on
	 * every exit path; resetting it here could leave play waiting on an
	 * already-exited worker. */
	g_mutex_unlock(&lock);
	if (worker)
	{
		g_thread_join(worker);
		worker = NULL;
		source = NULL;
	}
	g_clear_pointer(&current_path, g_free);
	ffaudio_clear_stream_title();
	if (close_output)
		plugin.output->close_audio();
}
static void ffaudio_start_output(void)
{
	FfInput *input;
	FfAudioConfig config;
	FfReplayGainConfig rg_config;
	const gchar *path;
	g_mutex_lock(&lock);
	if (!opening || !open_done || playing || output_claimed)
	{
		g_mutex_unlock(&lock);
		return;
	}
	/* One claimant at a time runs open_audio, config load and title
	 * lookup outside the lock; stop waits for the claim to clear before
	 * it joins the worker and frees shared state. */
	output_claimed = TRUE;
	input = source;
	path = current_path;
	g_mutex_unlock(&lock);
	if (!input)
	{
		g_mutex_lock(&lock);
		opening = FALSE;
		output_claimed = FALSE;
		g_cond_broadcast(&changed);
		g_mutex_unlock(&lock);
		return;
	}
	if (!plugin.output->open_audio(FMT_S16_NE, input->sample_rate,
				       input->channels))
	{
		g_mutex_lock(&lock);
		output_error = TRUE;
		opening = FALSE;
		output_claimed = FALSE;
		ff_cancel_request(&cancel);
		g_cond_broadcast(&changed);
		g_mutex_unlock(&lock);
		return;
	}
	ff_audio_config_load(&config);
	rg_config.use_replaygain = config.use_replaygain;
	rg_config.use_anticlip = config.use_anticlip;
	rg_config.use_booster = config.use_booster;
	rg_config.replaygain_mode = config.replaygain_mode;
	replaygain = ff_replaygain_setup(&rg_config, input->format,
					 input->stream_index);
	g_autofree char *network_title = ffaudio_take_stream_title();
	g_autofree char *formatted = ffaudio_input_title(path, input,
							 &config);
	const char *title = network_title ? network_title : formatted;
	ff_audio_config_clear(&config);
	g_mutex_lock(&lock);
	gboolean committed = opening;
	if (committed)
	{
		output_opened = TRUE;
		playlist_set_info_identity(playback_identity, title,
				ff_metadata_duration_int(input->duration_ms),
				ff_metadata_bitrate_int(input->bitrate_bps),
				input->sample_rate, input->channels);
		playing = TRUE;
		opening = FALSE;
	}
	output_claimed = FALSE;
	g_cond_broadcast(&changed);
	g_mutex_unlock(&lock);
	if (!committed)
		plugin.output->close_audio();
}
static void ffaudio_play(char *path)
{
	ffaudio_stop();
	gboolean network = ffaudio_is_network_url(path);
	FfPlayRequest *request = g_new0(FfPlayRequest, 1);
	PlaybackIdentity identity = playlist_notify_playback_identity();
	request->path = g_strdup(path);
	request->network = network;
	if (network)
		ff_audio_config_load(&request->config);
	g_mutex_lock(&lock);
	cancel = (FfCancel){ 0 };
	open_done = paused = eof = FALSE;
	opening = TRUE;
	output_error = FALSE;
	seek_ms = -1;
	playback_identity = identity;
	current_path = g_strdup(path);
	g_mutex_unlock(&lock);
	worker = g_thread_new("ffaudio", ffaudio_worker, request);
	if (!network)
	{
		g_mutex_lock(&lock);
		while (!open_done)
			g_cond_wait(&changed, &lock);
		g_mutex_unlock(&lock);
		ffaudio_start_output();
	}
}
static void ffaudio_pause(short value)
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
static void ffaudio_seek(int seconds)
{
	g_mutex_lock(&lock);
	gboolean network = current_path &&
		ffaudio_is_network_url(current_path);
	gboolean seekable = playing ? source &&
		(!network || source->duration_ms >= 0) :
		opening && !network;
	if (seekable)
	{
		seek_ms = CLAMP((gint64)seconds * 1000, 0, G_MAXINT);
		g_cond_signal(&changed);
	}
	g_mutex_unlock(&lock);
}
static int ffaudio_time(void)
{
	g_mutex_lock(&lock);
	if (opening && open_done)
	{
		g_mutex_unlock(&lock);
		ffaudio_start_output();
		g_mutex_lock(&lock);
	}
	int time = output_error ? -2 : -1;
	if (opening)
		time = seek_ms >= 0 ? seek_ms : 0;
	else if (playing && !output_error)
	{
		if (seek_ms >= 0)
			time = seek_ms;
		else if (!eof)
			time = plugin.output->output_time();
		else if (plugin.output->buffer_playing())
		{
			int output_time = plugin.output->output_time();
			int written_time = plugin.output->written_time();
			/* The output still holds audio, so the clocks end
			   the track only once the position reaches the
			   written clock: a position held behind it by an
			   unplayed tail must not converge into EOF. */
			if (output_time == -2)
				time = -2;
			else if (output_time <= 0 || written_time <= 0 ||
				 output_time < written_time)
				time = MAX(output_time, 0);
		}
		else if (plugin.output->output_time() == -2)
			time = -2;
		if (time == -2)
			output_error = TRUE;
	}
	g_mutex_unlock(&lock);
	return time;
}
static InputPlugin plugin = {
	.description = FFAUDIO_DESCRIPTION,
	.init = ffaudio_config_init_plugin,
	.about = ffaudio_about,
	.configure = ffaudio_configure,
	.is_our_file = ffaudio_claim,
	.get_song_info = ffaudio_song_info,
	.file_info_box = ffaudio_file_info_box,
	.play_file = ffaudio_play,
	.stop = ffaudio_stop,
	.cleanup = ffaudio_stop,
	.pause = ffaudio_pause,
	.seek = ffaudio_seek,
	.get_time = ffaudio_time,
	.set_eq = ffaudio_eq_set_legacy,
};
InputPlugin *get_iplugin_info(void)
{
	return &plugin;
}
InputPlugin *ffaudio_eq_db_plugin(void)
{
	return &plugin;
}
