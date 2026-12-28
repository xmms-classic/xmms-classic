#include "metadata.h"

#include <glib.h>
#include "../ffmpeg/probe.h"
#include "../file-info.h"
#include "../input-tags.h"
#include "config.h"
#include "network.h"
#include "policy.h"

int ffaudio_claim(char *path)
{
	FfInput *input;

	if (g_uri_peek_scheme(path))
		return ffaudio_claim_url(path);
	if (ff_input_open(path, &ffaudio_policy, NULL, &input) < 0)
		return FALSE;
	ff_input_close(input);
	return TRUE;
}

gchar *ffaudio_title(const InputTags *tags, const char *path,
			    const FfAudioConfig *config)
{
	if (ffaudio_is_network_url(path))
		return ffaudio_url_title(tags, path, config);
	return input_tags_title_format(
		tags, path, config->tag_override ? config->tag_format : NULL);
}

void ffaudio_song_info(char *path, char **title, int *length)
{
	*title = NULL;
	*length = -1;
	if (ffaudio_is_network_url(path))
	{
		/* Metadata lookups stay local-only: never open the network. */
		FfAudioConfig config;
		InputTags empty = { 0 };

		ff_audio_config_load(&config);
		*title = ffaudio_title(&empty, path, &config);
		ff_audio_config_clear(&config);
		return;
	}
	FfInput *input;

	if (ff_input_open(path, &ffaudio_policy, NULL, &input) < 0)
		return;
	FfAudioConfig config;

	ff_audio_config_load(&config);
	*title = ffaudio_title(&input->tags, path, &config);
	ff_audio_config_clear(&config);
	*length = MIN(input->duration_ms, G_MAXINT);
	ff_input_close(input);
}

typedef struct
{
	FfInput *input;
} FfFileInfoResult;

static gpointer ffaudio_file_info_probe(gpointer data, GCancellable *cancel)
{
	const char *path = data;
	FfInput *input;
	FfFileInfoResult *result;

	if (g_cancellable_is_cancelled(cancel))
		return NULL;
	if (ff_input_open(path, &ffaudio_policy, NULL, &input) < 0)
		return NULL;
	if (g_cancellable_is_cancelled(cancel))
	{
		ff_input_close(input);
		return NULL;
	}
	result = g_new0(FfFileInfoResult, 1);
	result->input = input;
	return result;
}

static void ffaudio_file_info_apply(gpointer data, CodecFileInfo *info)
{
	FfFileInfoResult *result = data;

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

static void ffaudio_file_info_free(gpointer data)
{
	FfFileInfoResult *result = data;

	if (!result)
		return;
	if (result->input)
		ff_input_close(result->input);
	g_free(result);
}

void ffaudio_file_info_box(char *path)
{
	const CodecFileInfo pending = { .duration_ms = -1, .bitrate_bps = -1 };

	codec_file_info_box_async(path, ffaudio_file_info_probe,
				  g_strdup(path), g_free,
				  ffaudio_file_info_apply,
				  ffaudio_file_info_free, &pending);
}

