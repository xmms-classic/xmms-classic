#ifndef XMMS_TEST_FFAUDIO_WMA_H
#define XMMS_TEST_FFAUDIO_WMA_H

#include "audio-fixture.h"

gchar *ffaudio_wma_make(AudioFixtureContext *ctx, const char *name,
			const char *codec, guint frames, guint channels,
			const char *tags, GError **error);
gchar *ffaudio_wma_read_bytes(const char *path, GByteArray **bytes);
gchar *ffaudio_wma_save_bytes(AudioFixtureContext *ctx, const char *name,
			      GByteArray *bytes);

#endif
