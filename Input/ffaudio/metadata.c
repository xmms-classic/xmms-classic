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
		return ffaudio_claim_url(path) ? TRUE : FALSE;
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

void ffaudio_file_info_box(char *path)
{
	FfInput *input;
	CodecFileInfo info = { .duration_ms = -1, .bitrate_bps = -1 };

	if (ff_input_open(path, &ffaudio_policy, NULL, &input) < 0)
	{
		codec_file_info_box(path, &info);
		return;
	}
	info = (CodecFileInfo) {
		.tags = &input->tags,
		.duration_ms = input->duration_ms,
		.bitrate_bps = input->bitrate_bps,
		.sample_rate = input->sample_rate,
		.channels = input->channels,
	};
	codec_file_info_box(path, &info);
	ff_input_close(input);
}

