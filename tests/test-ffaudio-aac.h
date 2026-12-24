#ifndef XMMS_TEST_FFAUDIO_AAC_H
#define XMMS_TEST_FFAUDIO_AAC_H

#include "audio-fixture.h"
#include "input-harness.h"

#ifndef AAC_MODULE
#define AAC_MODULE ""
#endif

gchar *ffaudio_aac_encode(AudioFixtureContext *ctx, const char *name,
			  guint frames, guint channels, const char *options,
			  const char *tags, GError **error);
gchar *ffaudio_aac_write_raw(AudioFixtureContext *ctx, const char *name,
			     const AudioFixturePcm *spec);
void ffaudio_aac_run_ffmpeg(gchar **argv);
GByteArray *ffaudio_aac_capture(const char *module, const char *path,
				gchar **title, int *length, guint channels,
				int rate);
void ffaudio_aac_register_cases(void);

#endif
