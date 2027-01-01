#ifndef XMMS_TEST_FFAUDIO_FIXTURE_H
#define XMMS_TEST_FFAUDIO_FIXTURE_H

#include "audio-fixture.h"
#include "input-harness.h"

#define FFAUDIO_VORBIS_FRAME_SLACK 1024

typedef enum
{
	FFAUDIO_GENERATOR_FFMPEG,
	FFAUDIO_GENERATOR_MP1,
	FFAUDIO_GENERATOR_MP2_ID3,
	FFAUDIO_GENERATOR_MPC7,
	FFAUDIO_GENERATOR_MPC8,
	FFAUDIO_GENERATOR_APE,
} FfAudioFixtureGenerator;

typedef struct
{
	const char *codec;
	const char *demuxer;
	const char *extension;
	const char *options;
	/* FFmpeg encoder name when it differs from the codec name. */
	const char *encoder;
	FfAudioFixtureGenerator generator;
	guint channels;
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
gchar *ffaudio_fixture_encode_opus(AudioFixtureContext *ctx,
				   const AudioFixturePcm *spec,
				   const char *name, const char *tags,
				   GError **error);
GByteArray *ffaudio_fixture_id3v24_tag(void);
void ffaudio_fixture_append_ape_tag(GByteArray *out);
GByteArray *ffaudio_fixture_build_mpc7(guint frames);
GByteArray *ffaudio_fixture_build_mpc8(guint frames, guint channels);
gboolean ffaudio_fixture_set_opus_gain(GByteArray *bytes, gint16 gain);
gboolean ffaudio_fixture_set_ogg_unknown_duration(GByteArray *bytes);
GByteArray *ffaudio_fixture_build_ape(guint frames, guint channels,
				      guint version, guint bps);
GByteArray *ffaudio_fixture_asf_metadata(const guint8 *data, gsize length,
					 const char *key, guint16 stream,
					 const char *value);
gchar *ffaudio_fixture_generate(const FfAudioFixtureFormat *format,
				AudioFixtureContext *ctx,
				const AudioFixturePcm *spec, guint output_channels,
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
void ffaudio_register_opus_tests(void);
void ffaudio_register_opus_case_tests(void);
void ffaudio_register_opus_effect_tests(void);
void ffaudio_register_aac_tests(void);
void ffaudio_register_wav_tests(void);
void ffaudio_register_replaygain_tests(void);
void ffaudio_register_replaygain_legacy_tests(void);
/* Call before any plugin loads; the config path is resolved once. */
const char *ffaudio_vorbis_config_dir(void);
void ffaudio_rg_write(gboolean use_replaygain, int replaygain_mode,
		      gboolean use_anticlip, gboolean use_booster);
void ffaudio_rg_clear(void);
void ffaudio_register_eq_tests(void);
void ffaudio_register_eq_native_tests(void);
void ffaudio_register_eq_band_tests(void);
void ffaudio_register_wma_tests(void);
void ffaudio_register_policy_tests(void);
void ffaudio_register_format_tests(void);
void ffaudio_register_seek_tests(void);
void ffaudio_register_ape_format_tests(void);
void ffaudio_register_ape_tests(void);
void ffaudio_register_output_tests(void);
void ffaudio_register_ape_file_info_test(void);
void ffaudio_register_config_tests(void);

#endif
