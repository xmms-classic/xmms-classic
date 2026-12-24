#ifndef XMMS_TEST_FFAUDIO_FIXTURE_H
#define XMMS_TEST_FFAUDIO_FIXTURE_H

#include "audio-fixture.h"
#include "input-harness.h"

typedef struct
{
	const char *codec;
	const char *demuxer;
	const char *extension;
	const char *options;
} FfAudioFixtureFormat;

extern const FfAudioFixtureFormat ffaudio_fixture_formats[];
extern const guint ffaudio_fixture_format_count;
extern const char *const ffaudio_fixture_tags;
extern const char *const ffaudio_fixture_flac_tags;

gchar *ffaudio_fixture_encode_clip(AudioFixtureContext *ctx, guint frames,
				   guint channels, const char *name,
				   const char *extra, GError **error);
gchar *ffaudio_fixture_encode_flac(AudioFixtureContext *ctx,
				   const AudioFixturePcm *spec, const char *name,
				   const char *tags, GError **error);
void ffaudio_fixture_reject(InputPlugin *plugin, char *path);
void ffaudio_register_edit_tests(void);
void ffaudio_register_flac_tests(void);
void ffaudio_register_policy_tests(void);

#endif
