#ifndef XMMS_FFAUDIO_METADATA_H
#define XMMS_FFAUDIO_METADATA_H

#include <glib.h>
#include "../input-tags.h"
#include "../ffmpeg/probe.h"
#include "config.h"

int ffaudio_claim(char *path);
void ffaudio_song_info(char *path, char **title, int *length);
void ffaudio_file_info_box(char *path);
gchar *ffaudio_title(const InputTags *tags, const char *path,
		     const FfAudioConfig *config);
gchar *ffaudio_input_title(const char *path, FfInput *input,
			   const FfAudioConfig *config);

#endif
