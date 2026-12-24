#ifndef XMMS_TEST_FFAUDIO_FIXTURE_H
#define XMMS_TEST_FFAUDIO_FIXTURE_H

#include "audio-fixture.h"
#include "input-harness.h"

/* FFmpeg's Vorbis decoder drops the final block before the last
 * granule, so a one-second fixture decodes up to 256 samples short; the
 * slack bound accommodates it. */
#define FFAUDIO_VORBIS_FRAME_SLACK 1024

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
void ffaudio_assert_close(const guint8 *actual, gsize actual_length,
			  const guint8 *expected, gsize expected_length);
int ffaudio_peak_of(const GByteArray *pcm);
GByteArray *ffaudio_cli_reference(AudioFixtureContext *ctx, const char *path);
void ffaudio_register_edit_tests(void);
void ffaudio_register_flac_tests(void);
void ffaudio_register_mp3_tests(void);
void ffaudio_register_vorbis_tests(void);
void ffaudio_register_replaygain_tests(void);
/* ReplayGain preferences live in the legacy "vorbis" config section.
 * The config path is resolved once per process, so call
 * ffaudio_vorbis_config_dir() once before any plugin loads. */
const char *ffaudio_vorbis_config_dir(void);
void ffaudio_rg_write(gboolean use_replaygain, int replaygain_mode,
		      gboolean use_anticlip, gboolean use_booster);
void ffaudio_rg_clear(void);
void ffaudio_register_eq_tests(void);
void ffaudio_register_policy_tests(void);

#endif
