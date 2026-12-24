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
	/* FFmpeg encoder name when it differs from the codec name. */
	const char *encoder;
} FfAudioFixtureFormat;

extern const FfAudioFixtureFormat ffaudio_fixture_formats[];
extern const guint ffaudio_fixture_format_count;
extern const char *const ffaudio_fixture_tags;
extern const char *const ffaudio_fixture_flac_tags;

const FfAudioFixtureFormat *ffaudio_fixture_format(const char *codec,
						   const char *demuxer);
gchar *ffaudio_fixture_encode_clip(AudioFixtureContext *ctx, guint frames,
				   guint channels, const char *name,
				   const char *extra, GError **error);
gchar *ffaudio_fixture_encode_flac(AudioFixtureContext *ctx,
				   const AudioFixturePcm *spec, const char *name,
				   const char *tags, GError **error);
gchar *ffaudio_fixture_encode_mp3(AudioFixtureContext *ctx,
				  const AudioFixturePcm *spec, const char *name,
				  const char *tags, GError **error);
gchar *ffaudio_fixture_encode_vorbis(AudioFixtureContext *ctx,
				     const AudioFixturePcm *spec,
				     const char *name, const char *tags,
				     GError **error);
void ffaudio_fixture_reject(InputPlugin *plugin, char *path);
void ffaudio_register_edit_tests(void);
void ffaudio_register_flac_tests(void);
void ffaudio_register_mp3_tests(void);
void ffaudio_register_vorbis_tests(void);
const char *ffaudio_vorbis_config_dir(void);
void ffaudio_register_eq_tests(void);
void ffaudio_register_policy_tests(void);

#endif
