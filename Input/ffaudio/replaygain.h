#ifndef XMMS_FFAUDIO_REPLAYGAIN_H
#define XMMS_FFAUDIO_REPLAYGAIN_H

#include <glib.h>
#include <libavformat/avformat.h>

/* Preferences follow the legacy Ogg Vorbis plugin's "vorbis" config
 * section so existing settings keep working. Everything defaults to off. */
typedef struct
{
	gboolean use_replaygain;
	gboolean use_anticlip;
	gboolean use_booster;
	/* Legacy integer mode: 0 is track, anything else is album. */
	int replaygain_mode;
} FfReplayGainConfig;

typedef struct
{
	gboolean active;
	gboolean booster;
	float scale;
} FfReplayGainParams;

void ff_replaygain_load_config(FfReplayGainConfig *config);
FfReplayGainParams ff_replaygain_setup(const FfReplayGainConfig *config,
				       const AVFormatContext *format,
				       int stream_index);
void ff_replaygain_apply(const FfReplayGainParams *params, gint16 *samples,
			 int count);
void ff_replaygain_apply_float(const FfReplayGainParams *params,
			       float *samples, int count);

#endif
