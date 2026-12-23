#ifndef XMMS_AUDIO_FIXTURE_H
#define XMMS_AUDIO_FIXTURE_H

#include <glib.h>

typedef enum
{
	AUDIO_FIXTURE_TONE,
	AUDIO_FIXTURE_SILENCE,
	AUDIO_FIXTURE_IMPULSE
} AudioFixtureWave;

typedef struct
{
	AudioFixtureWave wave;
	double frequency;
	double amplitude;
	guint impulse_frame;
} AudioFixtureChannel;

typedef struct
{
	guint sample_rate;
	guint frames;
	guint channels;
	AudioFixtureChannel channel[2];
} AudioFixturePcm;

typedef enum
{
	AUDIO_FIXTURE_FORMAT_WAV_PCM_S16LE,
	AUDIO_FIXTURE_FORMAT_M4A_AAC,
	AUDIO_FIXTURE_FORMAT_M4A_ALAC,
	AUDIO_FIXTURE_FORMAT_ADTS_AAC,
	AUDIO_FIXTURE_FORMAT_APE,
	AUDIO_FIXTURE_FORMAT_COUNT
} AudioFixtureFormat;

typedef struct
{
	const char *name;
	const char *extension;
	const char *encoder;
	const char *muxer;
	const char *extra_args;
	gboolean lossless;
	gboolean decode_only;
	const char *unsupported_reason;
} AudioFixtureFormatInfo;

typedef enum
{
	AUDIO_FIXTURE_EXPECT_EQUIVALENT_DECODED,
	AUDIO_FIXTURE_EXPECT_METADATA_FALLBACK,
	AUDIO_FIXTURE_EXPECT_REJECT_OR_RECOVER
} AudioFixtureExpectation;

typedef enum
{
	AUDIO_FIXTURE_EDIT_TRAILING_DATA,
	AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG,
	AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE,
	AUDIO_FIXTURE_EDIT_COUNT
} AudioFixtureEditKind;

typedef struct
{
	AudioFixtureEditKind kind;
	const char *name;
	AudioFixtureExpectation expectation;
	const char *expectation_text;
	const char *changed_structure;
	gsize default_bytes;
} AudioFixtureEditInfo;

typedef struct AudioFixtureContext AudioFixtureContext;

typedef struct
{
	GByteArray *pcm;
	guint frames;
	guint sample_rate;
	guint channels;
} AudioFixtureDecoded;

AudioFixtureContext *audio_fixture_context_new(const char *label);
void audio_fixture_context_free(AudioFixtureContext *ctx);
const char *audio_fixture_tool_version(AudioFixtureContext *ctx);
const char *audio_fixture_rerun_command(const AudioFixtureContext *ctx);
void audio_fixture_set_seed(AudioFixtureContext *ctx, guint32 seed);
void audio_fixture_begin_case(AudioFixtureContext *ctx, const char *name);
const char *audio_fixture_case_dir(const AudioFixtureContext *ctx);

AudioFixturePcm audio_fixture_tone_clip(guint rate, guint frames,
					guint channels, double frequency);
gint16 *audio_fixture_render_pcm(const AudioFixturePcm *spec,
				 gsize *bytes);
gboolean audio_fixture_pcm_verify(const AudioFixturePcm *spec,
				  const gint16 *samples, gsize bytes,
				  GError **error);

const AudioFixtureFormatInfo *audio_fixture_format_info(AudioFixtureFormat format);
gboolean audio_fixture_format_supported(AudioFixtureContext *ctx,
					AudioFixtureFormat format,
					gchar **reason);
gboolean audio_fixture_require_encoder(AudioFixtureContext *ctx,
				       const char *encoder, GError **error);

gchar *audio_fixture_encode(AudioFixtureContext *ctx,
			    const AudioFixturePcm *spec,
			    AudioFixtureFormat format, const char *name,
			    const char *extra_args, GError **error);
gchar *audio_fixture_encode_custom(AudioFixtureContext *ctx,
				   const AudioFixturePcm *spec,
				   const char *name,
				   const char *required_encoder,
				   const char *options,
				   const char *extra_args,
				   GError **error);

gboolean audio_fixture_decode(AudioFixtureContext *ctx, const char *path,
			      AudioFixtureDecoded *decoded, GError **error);
void audio_fixture_decoded_clear(AudioFixtureDecoded *decoded);
gboolean audio_fixture_verify_clean(AudioFixtureContext *ctx,
				    const AudioFixturePcm *spec,
				    const char *path, gboolean lossless,
				    GError **error);

const AudioFixtureEditInfo *audio_fixture_edit_info(AudioFixtureEditKind kind);
gchar *audio_fixture_encode_verified(AudioFixtureContext *ctx,
				     const AudioFixturePcm *spec,
				     AudioFixtureFormat format,
				     const char *name, const char *extra_args,
				     GError **error);
gchar *audio_fixture_derive(AudioFixtureContext *ctx, const char *clean_path,
			    const char *name, AudioFixtureEditKind kind,
			    gsize bytes, guint32 seed, GError **error);
gboolean audio_fixture_edit_equivalent(AudioFixtureContext *ctx,
				       const char *clean_path,
				       const char *edited_path,
				       GError **error);
const char *audio_fixture_expectation_name(AudioFixtureExpectation expectation);

G_DEFINE_AUTOPTR_CLEANUP_FUNC(AudioFixtureContext, audio_fixture_context_free)
G_DEFINE_AUTOPTR_CLEANUP_FUNC(AudioFixtureDecoded,
			      audio_fixture_decoded_clear)

#endif
