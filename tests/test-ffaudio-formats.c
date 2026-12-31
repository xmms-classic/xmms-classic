#include <glib/gstdio.h>
#include <string.h>
#include "Input/ffmpeg/decoder.h"
#include "test-ffaudio-policy.h"
#include <libavutil/common.h>

static void build_case(const ExpectedFormat *expected,
		       AudioFixtureContext *ctx, const char *name,
		       guint channels, gchar **path, GError **error)
{
	const FfAudioFixtureFormat *fixture = ffaudio_policy_find_fixture(expected);

	g_assert_nonnull(fixture);
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, channels,
						       440.0);
	g_autofree gchar *filename = g_strdup_printf("%s.%s", name,
						     fixture->extension);

	*path = ffaudio_fixture_generate(fixture, ctx, &spec, channels,
					 filename, ffaudio_fixture_tags, error);
}

static void assert_samples_close(const guint8 *actual, gsize actual_length,
				 const guint8 *expected, gsize expected_length)
{
	g_assert_cmpuint(actual_length, ==, expected_length);
	g_assert_cmpuint(actual_length % sizeof(gint16), ==, 0);
	const gint16 *a = (const gint16 *) actual;
	const gint16 *b = (const gint16 *) expected;
	gsize count = actual_length / sizeof(gint16);

	for (gsize i = 0; i < count; i++)
	{
		int difference = ABS((int) a[i] - (int) b[i]);

		g_assert_cmpint(difference, <=, 2);
	}
}

static GByteArray *decode_stereo(const char *path)
{
	FfInput *input = NULL;
	FfDecoder *decoder = NULL;

	g_assert_cmpint(ff_input_open(path, &ffaudio_policy, NULL, &input), ==, 0);
	g_assert_nonnull(input);
	g_assert_cmpint(input->sample_rate, ==, 48000);
	g_assert_cmpint(input->channels, ==, 2);
	g_assert_cmpint(ff_decoder_open(input->format, input->stream_index, NULL,
					&decoder), ==, 0);
	GByteArray *out = g_byte_array_new();
	gboolean done = FALSE;

	for (guint reads = 0; reads < 10000 && !done; reads++)
	{
		FfPcm pcm;
		int ret = ff_decoder_read(decoder, &pcm);

		if (ret == AVERROR_EOF)
		{
			done = TRUE;
			break;
		}
		g_assert_cmpint(ret, ==, 0);
		g_assert_cmpint(pcm.channels, ==, 2);
		g_assert_cmpint(pcm.sample_rate, ==, 48000);
		g_assert_cmpint(pcm.frames, >, 0);
		if (pcm.fsamples)
		{
			int count = pcm.frames * pcm.channels;
			gint16 *quantized = g_new(gint16, count);

			for (int i = 0; i < count; i++)
				quantized[i] = av_clip_int16(lrintf(
					pcm.fsamples[i] * 32768.0f));
			g_byte_array_append(out, (const guint8 *) quantized,
					    count * sizeof(gint16));
			g_free(quantized);
		}
		else
		{
			int bytes = ff_pcm_bytes(&pcm);

			g_assert_cmpint(bytes, >, 0);
			g_byte_array_append(out, (const guint8 *) pcm.samples, bytes);
		}
	}
	g_assert_true(done);
	ff_decoder_close(decoder);
	ff_input_close(input);
	return out;
}

static void test_stereo(gconstpointer data)
{
	const ExpectedFormat *expected = data;
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-policy-stereo");
	GError *error = NULL;
	g_autofree gchar *case_name = g_strdup_printf("%s-%s",
		expected->demuxer, expected->codec);

	audio_fixture_begin_case(ctx, case_name);
	g_autofree gchar *path = NULL;

	build_case(expected, ctx, "stereo", 2, &path, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	AudioFixtureDecoded reference = { 0 };

	g_assert_true(audio_fixture_decode(ctx, path, &reference, &error));
	g_assert_no_error(error);
	GByteArray *actual = decode_stereo(path);

	g_assert_cmpuint(actual->len, >, 0);
	assert_samples_close(actual->data, actual->len,
			     reference.pcm->data, reference.pcm->len);
	gsize frames = actual->len / (2 * sizeof(gint16));
	const gint16 *samples = (const gint16 *) actual->data;
	int left_peak = 0, right_peak = 0;

	for (gsize i = 0; i < frames; i++)
	{
		left_peak = MAX(left_peak, ABS(samples[i * 2]));
		right_peak = MAX(right_peak, ABS(samples[i * 2 + 1]));
	}
	g_assert_cmpint(left_peak, >, 1000);
	g_assert_cmpint(left_peak, >, right_peak * 4);
	audio_fixture_decoded_clear(&reference);
	g_byte_array_unref(actual);
}

static void check_truncated(const char *path, guint channels)
{
	FfInput *input = NULL;
	int ret = ff_input_open(path, &ffaudio_policy, NULL, &input);

	if (ret < 0)
	{
		g_assert_null(input);
		return;
	}
	FfDecoder *decoder = NULL;

	g_assert_cmpint(ff_decoder_open(input->format, input->stream_index, NULL,
					&decoder), ==, 0);
	guint64 frames = 0;
	gboolean done = FALSE;

	for (guint reads = 0; reads < 1000 && !done; reads++)
	{
		FfPcm pcm;
		int read = ff_decoder_read(decoder, &pcm);

		if (read != 0)
		{
			g_assert_cmpint(read, <, 0);
			done = TRUE;
			break;
		}
		g_assert_cmpint(pcm.channels, ==, channels);
		frames += pcm.frames;
		g_assert_cmpuint(frames, <=, 42 * 1152);
	}
	g_assert_true(done);
	ff_decoder_close(decoder);
	ff_input_close(input);
}

static gchar *copy_fixture(const ExpectedFormat *expected,
			   AudioFixtureContext *ctx, const char *name,
			   GByteArray **bytes_out)
{
	GError *error = NULL;
	g_autofree gchar *clean = NULL;

	guint channels = expected->channels ? expected->channels : 1;

	build_case(expected, ctx, "clean", channels, &clean, &error);
	g_assert_no_error(error);
	g_assert_nonnull(clean);
	g_autofree gchar *data = NULL;
	gsize length = 0;

	gboolean read = g_file_get_contents(clean, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	GByteArray *bytes = g_byte_array_new();

	g_byte_array_append(bytes, (const guint8 *) data, length);
	*bytes_out = bytes;
	return g_build_filename(audio_fixture_case_dir(ctx), name, NULL);
}

static gboolean save_bytes(const char *path, GByteArray *bytes)
{
	return g_file_set_contents(path, (const gchar *) bytes->data,
				   bytes->len, NULL);
}

static void test_musepack_malformed(gconstpointer data)
{
	const ExpectedFormat *expected = data;
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-musepack-malformed");
	GError *error = NULL;
	g_autofree gchar *case_name = g_strdup_printf("%s-malformed",
		expected->demuxer);

	audio_fixture_begin_case(ctx, case_name);
	GByteArray *bytes = NULL;
	g_autofree gchar *path = copy_fixture(expected, ctx, "malformed.bin",
					      &bytes);

	if (!strcmp(expected->demuxer, "mpc"))
	{
		g_assert_cmpuint(bytes->len, >, 24);
		bytes->data[11] = 0x20;
	}
	else
	{
		g_assert_cmpuint(bytes->len, >, 12);
		bytes->data[11] = 7;
	}
	g_assert_true(save_bytes(path, bytes));
	g_byte_array_unref(bytes);
	FfInput *input = NULL;

	g_assert_cmpint(ff_input_open(path, &ffaudio_policy, NULL, &input), <, 0);
	g_assert_null(input);
}

static void test_musepack_truncated(gconstpointer data)
{
	const ExpectedFormat *expected = data;
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-musepack-truncated");
	g_autofree gchar *case_name = g_strdup_printf("%s-truncated",
		expected->demuxer);

	audio_fixture_begin_case(ctx, case_name);
	GByteArray *bytes = NULL;
	g_autofree gchar *path = copy_fixture(expected, ctx, "truncated.bin",
					      &bytes);

	g_assert_cmpuint(bytes->len, >, 64);
	g_byte_array_set_size(bytes, bytes->len / 2);
	g_assert_true(save_bytes(path, bytes));
	g_byte_array_unref(bytes);
	check_truncated(path, expected->channels ? expected->channels : 1);
}

static void test_musepack_single_frame(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-musepack-single-frame");
	GByteArray *bytes = ffaudio_fixture_build_mpc8(1, 1);

	audio_fixture_begin_case(ctx, "mpc8-single-frame");
	g_assert_nonnull(bytes);
	g_assert_cmpuint(bytes->len, >, 4);
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), "single.mpc8", NULL);

	gboolean written = g_file_set_contents(path,
					       (const gchar *) bytes->data,
					       bytes->len, NULL);

	g_assert_true(written);
	g_byte_array_unref(bytes);
	FfInput *input = NULL;

	g_assert_cmpint(ff_input_open(path, &ffaudio_policy, NULL, &input), ==, 0);
	g_assert_nonnull(input);
	g_assert_cmpint(input->sample_rate, ==, 48000);
	g_assert_cmpint(input->channels, ==, 1);
	g_assert_cmpint(input->duration_ms, ==, 24);
	FfDecoder *decoder = NULL;

	g_assert_cmpint(ff_decoder_open(input->format, input->stream_index, NULL,
					&decoder), ==, 0);
	FfPcm pcm;
	int ret = ff_decoder_read(decoder, &pcm);

	if (ret == 0)
	{
		g_assert_cmpint(pcm.channels, ==, 1);
		g_assert_cmpint(pcm.sample_rate, ==, 48000);
	}
	else
		g_assert_cmpint(ret, ==, AVERROR_EOF);
	ff_decoder_close(decoder);
	ff_input_close(input);
}

static void add_musepack_case(const char *path, GTestDataFunc func,
			      const ExpectedFormat *expected)
{
	g_test_add_data_func(path, (gpointer) expected, func);
}


static void test_late_error_policy(void)
{
	const ExpectedFormat *wav = ffaudio_policy_find_expected(
		ffaudio_policy_expected_formats,
		ffaudio_policy_expected_format_count, "wav",
		AV_CODEC_ID_PCM_S16LE);
	const ExpectedFormat *flac = ffaudio_policy_find_expected(
		ffaudio_policy_expected_formats,
		ffaudio_policy_expected_format_count, "flac",
		AV_CODEC_ID_FLAC);
	const ExpectedFormat *mp3 = ffaudio_policy_find_expected(
		ffaudio_policy_expected_formats,
		ffaudio_policy_expected_format_count, "mp3",
		AV_CODEC_ID_MP3);

	g_assert_false(ffaudio_policy_bounded_late_error(wav,
		AVERROR_INVALIDDATA, 100, 100));
	g_assert_false(ffaudio_policy_bounded_late_error(flac,
		AVERROR_INVALIDDATA, 99, 100));
	g_assert_true(ffaudio_policy_bounded_late_error(flac,
		AVERROR_INVALIDDATA, 100, 100));
	g_assert_false(ffaudio_policy_bounded_late_error(flac,
		AVERROR_INVALIDDATA, 101, 100));
	g_assert_false(ffaudio_policy_bounded_late_error(flac,
		AVERROR_EOF, 100, 100));
	g_assert_true(ffaudio_policy_bounded_late_error(mp3,
		AVERROR_INVALIDDATA, 100, 100));
	g_assert_false(ffaudio_policy_bounded_late_error(mp3,
		AVERROR_INVALIDDATA, 99, 100));
	g_assert_false(ffaudio_policy_bounded_late_error(mp3,
		AVERROR_EOF, 100, 100));
}

void ffaudio_register_format_tests(void)
{
	g_test_add_func("/ffaudio/policy/late-error-policy",
			test_late_error_policy);
	ffaudio_register_ape_format_tests();
	for (guint i = 0; i < ffaudio_policy_expected_format_count; i++)
	{
		const ExpectedFormat *expected =
			&ffaudio_policy_expected_formats[i];

		if (expected->stereo_checked)
		{
			g_autofree gchar *path = ffaudio_policy_case_path(
				expected, "stereo");

			g_test_add_data_func(path, (gpointer) expected,
					     test_stereo);
		}
	}
	const ExpectedFormat *sv7 = ffaudio_policy_find_expected(
		ffaudio_policy_expected_formats,
		ffaudio_policy_expected_format_count, "mpc",
		AV_CODEC_ID_MUSEPACK7);
	const ExpectedFormat *sv8 = ffaudio_policy_find_expected(
		ffaudio_policy_expected_formats,
		ffaudio_policy_expected_format_count, "mpc8",
		AV_CODEC_ID_MUSEPACK8);

	g_assert_nonnull(sv7);
	g_assert_nonnull(sv8);
	add_musepack_case("/ffaudio/musepack/sv7-malformed",
			  test_musepack_malformed, sv7);
	add_musepack_case("/ffaudio/musepack/sv7-truncated",
			  test_musepack_truncated, sv7);
	add_musepack_case("/ffaudio/musepack/sv8-malformed",
			  test_musepack_malformed, sv8);
	add_musepack_case("/ffaudio/musepack/sv8-truncated",
			  test_musepack_truncated, sv8);
	g_test_add_func("/ffaudio/musepack/sv8-single-frame",
			test_musepack_single_frame);
}
