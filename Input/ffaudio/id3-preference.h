#ifndef XMMS_FFAUDIO_ID3_PREFERENCE_H
#define XMMS_FFAUDIO_ID3_PREFERENCE_H

#include "../ffmpeg/probe.h"
#include "config.h"

int ffaudio_id3_parse_genre(const char *text);
void ffaudio_apply_id3_preference(const char *path, FfInput *input,
				  const FfAudioConfig *config);

#endif
