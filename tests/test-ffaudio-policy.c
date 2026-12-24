#include <glib/gstdio.h>
#include <libavcodec/avcodec.h>
#include <libavutil/error.h>
#include "Input/ffaudio/policy.h"
#include "Input/ffmpeg/decoder.h"
#include "test-ffaudio-fixture.h"

#define POLICY_RATE 48000
#define POLICY_FRAMES 48000
#define POLICY_SEEK_MS 500

typedef enum
{
	POLICY_CLEAN = 1 << 0,
	POLICY_SEEK = 1 << 1,
	POLICY_METADATA = 1 << 2,
	POLICY_VARIATION = 1 << 3,
	POLICY_REJECTION = 1 << 4
} PolicyCase;

#define POLICY_ALL_CASES (POLICY_CLEAN | POLICY_SEEK | POLICY_METADATA | \
			  POLICY_VARIATION | POLICY_REJECTION)

typedef struct
{
	const char *codec;
	const char *demuxer;
	enum AVCodecID codec_id;
	guint cases;
	const char *limits;
} ExpectedFormat;

typedef struct
{
	const char *demuxer;
	const guint8 *header;
	const guint8 *header_mask;
	gsize header_size;
	gint64 probe_limit;
	gboolean bounded;
	int max_channels;
} ExpectedContainer;

static const guint8 expected_wav_header[12] = {
	'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E'
};
static const guint8 expected_wav_mask[12] = {
	0xff, 0xff, 0xff, 0xff, 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff
};
static const guint8 expected_flac_header[12] = {
	'f', 'L', 'a', 'C', 0, 0, 0, 34, 0, 0, 0, 0
};
static const guint8 expected_flac_mask[12] = {
	0xff, 0xff, 0xff, 0xff, 0x7f, 0xff, 0xff, 0xff, 0, 0, 0, 0
};

static const ExpectedContainer expected_containers[] = {
	{
		.demuxer = "wav", .header = expected_wav_header,
		.header_mask = expected_wav_mask, .header_size = 12,
		.probe_limit = 256 * 1024, .bounded = TRUE, .max_channels = 2,
	},
	{
		.demuxer = "flac", .header = expected_flac_header,
		.header_mask = expected_flac_mask, .header_size = 12,
		.probe_limit = 4 * 1024 * 1024, .bounded = TRUE, .max_channels = 2,
	},
};

static const ExpectedFormat expected_formats[] = {
	{ "pcm_u8", "wav", AV_CODEC_ID_PCM_U8, POLICY_ALL_CASES, NULL },
	{ "pcm_s16le", "wav", AV_CODEC_ID_PCM_S16LE, POLICY_ALL_CASES, NULL },
	{ "pcm_s24le", "wav", AV_CODEC_ID_PCM_S24LE, POLICY_ALL_CASES, NULL },
	{ "pcm_s32le", "wav", AV_CODEC_ID_PCM_S32LE, POLICY_ALL_CASES, NULL },
	{ "pcm_f32le", "wav", AV_CODEC_ID_PCM_F32LE, POLICY_ALL_CASES, NULL },
	{ "pcm_f64le", "wav", AV_CODEC_ID_PCM_F64LE, POLICY_ALL_CASES, NULL },
	{ "pcm_alaw", "wav", AV_CODEC_ID_PCM_ALAW, POLICY_ALL_CASES, NULL },
	{ "pcm_mulaw", "wav", AV_CODEC_ID_PCM_MULAW, POLICY_ALL_CASES, NULL },
	{ "flac", "flac", AV_CODEC_ID_FLAC, POLICY_ALL_CASES, NULL },
};

static const ExpectedFormat *find_expected_format(const char *demuxer,
						 enum AVCodecID codec)
{
	for (guint i = 0; i < G_N_ELEMENTS(expected_formats); i++)
		if (expected_formats[i].codec_id == codec &&
		    !g_strcmp0(expected_formats[i].demuxer, demuxer))
			return &expected_formats[i];
	return NULL;
}

static const ExpectedContainer *find_expected_container(const char *demuxer)
{
	for (guint i = 0; i < G_N_ELEMENTS(expected_containers); i++)
		if (!g_strcmp0(expected_containers[i].demuxer, demuxer))
			return &expected_containers[i];
	return NULL;
}

static const FfFormatPolicy *find_production_format(const char *demuxer,
						   enum AVCodecID codec)
{
	for (guint i = 0; i < ffaudio_format_count; i++)
		if (ffaudio_formats[i].codec == codec &&
		    !g_strcmp0(ffaudio_formats[i].demuxer, demuxer))
			return &ffaudio_formats[i];
	return NULL;
}

static const FfAudioContainerPolicy *find_production_container(const char *demuxer)
{
	for (guint i = 0; i < ffaudio_container_count; i++)
		if (!g_strcmp0(ffaudio_containers[i].demuxer, demuxer))
			return &ffaudio_containers[i];
	return NULL;
}

static const FfAudioFixtureFormat *find_fixture(const ExpectedFormat *expected)
{
	for (guint i = 0; i < ffaudio_fixture_format_count; i++)
		if (!g_strcmp0(ffaudio_fixture_formats[i].codec, expected->codec))
			return &ffaudio_fixture_formats[i];
	return NULL;
}

static gchar *generate(const ExpectedFormat *expected, AudioFixtureContext *ctx,
		       const char *name, guint output_channels, GError **error)
{
	const FfAudioFixtureFormat *fixture = find_fixture(expected);

	g_assert_nonnull(fixture);
	AudioFixturePcm spec = audio_fixture_tone_clip(
		POLICY_RATE, POLICY_FRAMES, 1, 440.0);
	g_autofree gchar *options = g_strdup_printf(
		"-ac %u %s", output_channels, fixture->options);
	g_autofree gchar *filename = g_strdup_printf("%s.%s", name,
						     fixture->extension);

	return audio_fixture_encode_custom(ctx, &spec, filename, fixture->codec,
					   options, ffaudio_fixture_tags, error);
}

static FfInput *open_policy(const ExpectedFormat *expected, const char *path)
{
	FfInput *input = NULL;
	int ret = ff_input_open(path, &ffaudio_policy, NULL, &input);

	if (ret < 0)
		g_test_message("ffaudio-policy: open %s failed: %s", path,
			       av_err2str(ret));
	g_assert_cmpint(ret, ==, 0);
	g_assert_nonnull(input);
	AVStream *stream = input->format->streams[input->stream_index];

	g_assert_cmpint(stream->codecpar->codec_id, ==, expected->codec_id);
	g_assert_cmpint(input->sample_rate, ==, POLICY_RATE);
	g_assert_cmpint(input->channels, ==, 1);
	return input;
}

static GByteArray *decode_policy(FfInput *input, gboolean seek,
				 gboolean allow_late_error)
{
	FfDecoder *decoder = NULL;

	g_assert_cmpint(ff_decoder_open(input->format, input->stream_index, NULL,
					&decoder), ==, 0);
	if (seek)
		g_assert_cmpint(ff_decoder_seek(decoder, POLICY_SEEK_MS), ==, 0);
	GByteArray *result = g_byte_array_new();
	gboolean first = TRUE;
	gboolean done = FALSE;

	for (guint reads = 0; reads < 10000 && !done; reads++)
	{
		FfPcm pcm;
		int ret = ff_decoder_read(decoder, &pcm);

		if (ret == AVERROR_EOF ||
		    (allow_late_error && ret == AVERROR_INVALIDDATA && result->len > 0))
		{
			done = TRUE;
			break;
		}
		g_assert_cmpint(ret, ==, 0);
		g_assert_cmpint(pcm.channels, ==, 1);
		g_assert_cmpint(pcm.sample_rate, ==, POLICY_RATE);
		g_assert_cmpint(pcm.frames, >, 0);
		if (seek && first)
		{
			g_assert_cmpint(pcm.position_ms, ==, POLICY_SEEK_MS);
			first = FALSE;
		}
		int bytes = ff_pcm_bytes(&pcm);

		g_assert_cmpint(bytes, >, 0);
		g_byte_array_append(result, (const guint8 *)pcm.samples, bytes);
	}
	g_assert_true(done);
	if (seek)
		g_assert_false(first);
	ff_decoder_close(decoder);
	return result;
}

static void assert_samples_close(const guint8 *actual, gsize actual_length,
				 const guint8 *expected, gsize expected_length)
{
	g_assert_cmpuint(actual_length, ==, expected_length);
	g_assert_cmpuint(actual_length % sizeof(gint16), ==, 0);
	const gint16 *a = (const gint16 *)actual;
	const gint16 *b = (const gint16 *)expected;

	for (gsize i = 0; i < actual_length / sizeof(gint16); i++)
	{
		int difference = ABS((int)a[i] - (int)b[i]);

		if (difference > 2)
		{
			g_test_message("ffaudio-policy: sample %zu differs by %d", i,
				       difference);
			g_assert_cmpint(difference, <=, 2);
		}
	}
}

static void assert_clean_reference(AudioFixtureContext *ctx, const char *path,
				   const GByteArray *actual)
{
	GError *error = NULL;
	AudioFixtureDecoded reference = { 0 };

	g_assert_true(audio_fixture_decode(ctx, path, &reference, &error));
	g_assert_no_error(error);
	assert_samples_close(actual->data, actual->len,
			     reference.pcm->data, reference.pcm->len);
	audio_fixture_decoded_clear(&reference);
}

static void test_coverage(void)
{
	g_assert_true(ffaudio_policy.formats == ffaudio_formats);
	for (guint i = 0; i < ffaudio_container_count; i++)
	{
		const FfAudioContainerPolicy *actual = &ffaudio_containers[i];
		const ExpectedContainer *expected =
			find_expected_container(actual->demuxer);

		if (!expected)
			g_test_message("unmatched production container %s",
				       actual->demuxer);
		g_assert_nonnull(expected);
		g_assert_cmpuint(actual->header_size, ==, expected->header_size);
		g_assert_cmpmem(actual->header, actual->header_size,
				expected->header, expected->header_size);
		g_assert_cmpmem(actual->header_mask, actual->header_size,
				expected->header_mask, expected->header_size);
		g_assert_cmpint(actual->probe_limit, ==, expected->probe_limit);
		g_assert_cmpint(actual->bounded, ==, expected->bounded);
	}
	for (guint i = 0; i < G_N_ELEMENTS(expected_containers); i++)
		g_assert_nonnull(find_production_container(
			expected_containers[i].demuxer));
	for (guint i = 0; i < ffaudio_format_count; i++)
	{
		const FfFormatPolicy *actual = &ffaudio_formats[i];
		const ExpectedFormat *expected =
			find_expected_format(actual->demuxer, actual->codec);

		if (!expected)
			g_test_message("unmatched production format %s/%s",
				       actual->demuxer, avcodec_get_name(actual->codec));
		g_assert_nonnull(expected);
		const ExpectedContainer *container =
			find_expected_container(actual->demuxer);

		g_assert_nonnull(container);
		g_assert_cmpint(actual->max_channels, ==, container->max_channels);
		const AVInputFormat *format = av_find_input_format(actual->demuxer);

		g_assert_nonnull(format);
		g_assert_true(ff_policy_accepts(&ffaudio_policy, format,
						actual->codec));
	}
	for (guint i = 0; i < G_N_ELEMENTS(expected_formats); i++)
	{
		const ExpectedFormat *expected = &expected_formats[i];
		const FfFormatPolicy *actual = find_production_format(
			expected->demuxer, expected->codec_id);

		if (!actual)
			g_test_message("missing production format %s/%s",
				       expected->demuxer, expected->codec);
		g_assert_nonnull(actual);
		g_assert_nonnull(find_fixture(expected));
		g_assert_true((expected->cases & (POLICY_CLEAN | POLICY_VARIATION |
						 POLICY_REJECTION)) ==
			      (POLICY_CLEAN | POLICY_VARIATION | POLICY_REJECTION));
		if (!(expected->cases & POLICY_SEEK) ||
		    !(expected->cases & POLICY_METADATA))
			g_assert_nonnull(expected->limits);
	}
	g_assert_cmpuint(ffaudio_container_count, ==,
			 G_N_ELEMENTS(expected_containers));
	g_assert_cmpuint(ffaudio_format_count, ==, G_N_ELEMENTS(expected_formats));
	g_assert_null(ffaudio_containers[ffaudio_container_count].demuxer);
	g_assert_null(ffaudio_formats[ffaudio_format_count].demuxer);
	const AVInputFormat *wav = av_find_input_format("wav");
	const AVInputFormat *flac = av_find_input_format("flac");

	g_assert_nonnull(wav);
	g_assert_nonnull(flac);
	g_assert_false(ff_policy_accepts(&ffaudio_policy, wav, AV_CODEC_ID_PCM_S8));
	g_assert_false(ff_policy_accepts(&ffaudio_policy, wav, AV_CODEC_ID_FLAC));
	g_assert_false(ff_policy_accepts(&ffaudio_policy, flac, AV_CODEC_ID_PCM_U8));
}

static void test_clean(gconstpointer data)
{
	const ExpectedFormat *expected = data;
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-policy-clean");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, expected->codec);
	g_autofree gchar *path = generate(expected, ctx, "clean", 1, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	FfInput *input = open_policy(expected, path);
	GByteArray *pcm = decode_policy(input, FALSE, FALSE);

	g_assert_cmpuint(pcm->len, >=, POLICY_FRAMES * sizeof(gint16));
	assert_clean_reference(ctx, path, pcm);
	g_byte_array_unref(pcm);
	ff_input_close(input);
}

static void test_seek(gconstpointer data)
{
	const ExpectedFormat *expected = data;
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-policy-seek");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, expected->codec);
	g_autofree gchar *path = generate(expected, ctx, "seek", 1, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	FfInput *reference_input = open_policy(expected, path);
	FfInput *sought_input = open_policy(expected, path);
	GByteArray *reference = decode_policy(reference_input, FALSE, FALSE);
	GByteArray *sought = decode_policy(sought_input, TRUE, FALSE);
	const gsize expected_offset =
		(POLICY_RATE * POLICY_SEEK_MS / 1000) * sizeof(gint16);

	g_assert_cmpuint(sought->len, <=, reference->len);
	gsize offset = reference->len - sought->len;
	g_assert_cmpuint(offset, >=, expected_offset - 2048 * sizeof(gint16));
	g_assert_cmpuint(offset, <=, expected_offset + 2048 * sizeof(gint16));
	assert_samples_close(sought->data, sought->len,
			     reference->data + offset, sought->len);
	g_byte_array_unref(reference);
	g_byte_array_unref(sought);
	ff_input_close(reference_input);
	ff_input_close(sought_input);
}

static void test_metadata(gconstpointer data)
{
	const ExpectedFormat *expected = data;
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-policy-metadata");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, expected->codec);
	g_autofree gchar *path = generate(expected, ctx, "metadata", 1, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	FfInput *input = open_policy(expected, path);

	g_assert_cmpstr(input->tags.artist, ==, "Trio");
	g_assert_cmpstr(input->tags.title, ==, "Rain");
	g_assert_cmpstr(input->tags.album, ==, "Weather");
	g_assert_cmpint(input->tags.track, ==, 3);
	g_assert_cmpint(input->tags.year, ==, 2025);
	g_assert_cmpint(input->duration_ms, ==, 1000);
	g_assert_cmpint(input->bitrate_bps, >, 0);
	ff_input_close(input);
}

static gchar *make_trailing_variation(const ExpectedFormat *expected,
				      AudioFixtureContext *ctx, const char *clean)
{
	GError *error = NULL;
	g_autofree gchar *data = NULL;
	gsize length = 0;

	gboolean read = g_file_get_contents(clean, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	GByteArray *bytes = g_byte_array_new();

	g_byte_array_append(bytes, (const guint8 *)data, length);
	for (guint i = 0; i < 313; i++)
	{
		guint8 value = (i * 37 + 0x29) & 0xff;

		g_byte_array_append(bytes, &value, 1);
	}
	const FfAudioFixtureFormat *fixture = find_fixture(expected);
	g_autofree gchar *name = g_strdup_printf("trailing.%s", fixture->extension);
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), name, NULL);

	gboolean written = g_file_set_contents(path, (const gchar *)bytes->data,
					       bytes->len, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	g_test_message("ffaudio-policy: offline generated PCM; mutation=313 trailing bytes; seed=0x29; format=%s",
		       expected->codec);
	g_byte_array_unref(bytes);
	return g_steal_pointer(&path);
}

static void test_variation(gconstpointer data)
{
	const ExpectedFormat *expected = data;
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-policy-variation");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, expected->codec);
	g_autofree gchar *clean = generate(expected, ctx, "clean", 1, &error);

	g_assert_no_error(error);
	g_assert_nonnull(clean);
	g_autofree gchar *variation = make_trailing_variation(expected, ctx, clean);
	FfInput *clean_input = open_policy(expected, clean);
	FfInput *variation_input = open_policy(expected, variation);
	GByteArray *clean_pcm = decode_policy(clean_input, FALSE, FALSE);
	GByteArray *variation_pcm = decode_policy(variation_input, FALSE, TRUE);

	g_assert_cmpstr(variation_input->tags.title, ==, "Rain");
	g_assert_cmpuint(variation_pcm->len, ==, clean_pcm->len);
	g_assert_cmpmem(variation_pcm->data, variation_pcm->len,
			clean_pcm->data, clean_pcm->len);
	g_byte_array_unref(clean_pcm);
	g_byte_array_unref(variation_pcm);
	ff_input_close(clean_input);
	ff_input_close(variation_input);
}

static void test_rejection(gconstpointer data)
{
	const ExpectedFormat *expected = data;
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-policy-rejection");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, expected->codec);
	g_autofree gchar *path = generate(expected, ctx, "multichannel", 6, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	FfInput *input = NULL;

	g_assert_cmpint(ff_input_open(path, &ffaudio_policy, NULL, &input), <, 0);
	g_assert_null(input);
}

static void add_policy_case(const ExpectedFormat *expected, const char *name,
			    guint flag, GTestDataFunc func)
{
	if (!(expected->cases & flag))
		return;
	g_autofree gchar *path = g_strdup_printf("/ffaudio/policy/%s/%s",
						 expected->codec, name);

	g_test_add_data_func(path, (gpointer)expected, func);
}

void ffaudio_register_policy_tests(void)
{
	g_test_add_func("/ffaudio/policy/coverage", test_coverage);
	for (guint i = 0; i < G_N_ELEMENTS(expected_formats); i++)
	{
		const ExpectedFormat *expected = &expected_formats[i];

		add_policy_case(expected, "clean", POLICY_CLEAN, test_clean);
		add_policy_case(expected, "seek", POLICY_SEEK, test_seek);
		add_policy_case(expected, "metadata", POLICY_METADATA, test_metadata);
		add_policy_case(expected, "variation", POLICY_VARIATION, test_variation);
		add_policy_case(expected, "rejection", POLICY_REJECTION, test_rejection);
	}
}
