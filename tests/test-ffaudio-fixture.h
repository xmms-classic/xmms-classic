#ifndef XMMS_TEST_FFAUDIO_FIXTURE_H
#define XMMS_TEST_FFAUDIO_FIXTURE_H

#include "audio-fixture.h"
#include "input-harness.h"

extern const char *const ffaudio_fixture_tags;

gchar *ffaudio_fixture_encode_clip(AudioFixtureContext *ctx, guint frames,
				   guint channels, const char *name,
				   const char *extra, GError **error);
void ffaudio_fixture_reject(InputPlugin *plugin, char *path);
gboolean ffaudio_fixture_generation_gap(const char *codec);
void ffaudio_register_edit_tests(void);
void ffaudio_register_flac_tests(void);

#endif
