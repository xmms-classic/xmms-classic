#include "metadata.h"

#include <glib.h>
#include "../ffmpeg/probe.h"
#include "../ffmpeg/file_info.h"
#include "../input-tags.h"
#include "config.h"
#include "id3-fileinfo.h"
#include "id3-preference.h"
#include "network.h"
#include "policy.h"
#ifdef HAVE_VORBIS_EDITOR
#include "../vorbis/editor.h"
#endif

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

gchar *ffaudio_input_title(const char *path, FfInput *input,
			   const FfAudioConfig *config)
{
	ffaudio_apply_id3_preference(path, input, config);
	return ffaudio_title(&input->tags, path, config);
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
	ffaudio_apply_id3_preference(path, input, &config);
	*title = ffaudio_title(&input->tags, path, &config);
	ff_audio_config_clear(&config);
	*length = ff_metadata_duration_int(input->duration_ms);
	ff_input_close(input);
}

void ffaudio_file_info_box(char *path)
{
#ifdef HAVE_VORBIS_EDITOR
	if (vorbis_editor_claim(path))
	{
		vorbis_file_info_box(path);
		return;
	}
#endif
	if (id3_file_info_claim(path))
	{
		id3_file_info_box(path);
		return;
	}
	ff_input_file_info_box_async(path, &ffaudio_policy);
}
