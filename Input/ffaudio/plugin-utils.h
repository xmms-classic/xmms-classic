#ifndef XMMS_FFAUDIO_PLUGIN_UTILS_H
#define XMMS_FFAUDIO_PLUGIN_UTILS_H

#include <glib.h>
#include "../ffmpeg/decoder.h"
#include "replaygain.h"

void ffaudio_config_init_plugin(void);
void ffaudio_about(void);
void ffaudio_quantize(const float *src, gint16 *dst, int count);
void ffaudio_apply_replaygain(const FfReplayGainParams *params,
			      const FfPcm *pcm);
void ffaudio_metadata_handler(gpointer user_data, const gchar *title);
gchar *ffaudio_take_stream_title(void);
void ffaudio_clear_stream_title(void);

#endif
