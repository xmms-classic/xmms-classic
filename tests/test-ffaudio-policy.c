#include <glib/gstdio.h>
#include <libavutil/common.h>
#include "Input/ffmpeg/decoder.h"
#include "test-ffaudio-policy.h"

#define POLICY_RATE 48000
#define POLICY_FRAMES 48000
#define POLICY_SEEK_MS 500

static guint expected_channels(const ExpectedFormat *expected)
{
	return expected->channels ? expected->channels : 1;
}

static void begin_policy_case(AudioFixtureContext *ctx,
			      const ExpectedFormat *expected)
{
	g_autofree gchar *name = g_strdup_printf("%s-%s",
						 expected->demuxer, expected->codec);

	audio_fixture_begin_case(ctx, name);
}

static gchar *generate(const ExpectedFormat *expected, AudioFixtureContext *ctx,
		       const char *name, guint output_channels, GError **error)
{
	const FfAudioFixtureFormat *fixture = ffaudio_policy_find_fixture(expected);

	g_assert_nonnull(fixture);
	guint source_channels = output_channels <= 2 ? output_channels : 1;
	AudioFixturePcm spec = audio_fixture_tone_clip(
		POLICY_RATE, POLICY_FRAMES, source_channels, 440.0);
	g_autofree gchar *filename = g_strdup_printf("%s.%s", name,
						     fixture->extension);

	return ffaudio_fixture_generate(fixture, ctx, &spec, output_channels,
					filename, ffaudio_fixture_tags, error);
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
	g_assert_cmpint(input->channels, ==, expected_channels(expected));
	return input;
}

static void append_pcm(GByteArray *result, const FfPcm *pcm)
{
	if (pcm->fsamples)
	{
		int count = pcm->frames * pcm->channels;
		gint16 *quantized = g_new(gint16, count);

		for (int i = 0; i < count; i++)
			quantized[i] = av_clip_int16(
				lrintf(pcm->fsamples[i] * 32768.0f));
		g_byte_array_append(result, (const guint8 *)quantized,
				    count * sizeof(gint16));
		g_free(quantized);
		return;
	}
	int bytes = ff_pcm_bytes(pcm);

	g_assert_cmpint(bytes, >, 0);
	g_byte_array_append(result, (const guint8 *)pcm->samples, bytes);
}

static GByteArray *decode_policy(FfInput *input,
	const ExpectedFormat *expected, gboolean seek, gsize bounded_bytes,
	int *terminal_error)
{
	FfDecoder *decoder = NULL;
	gint64 seek_ms = expected->seek_ms ? expected->seek_ms : POLICY_SEEK_MS;

	g_assert_cmpint(ff_decoder_open(input->format, input->stream_index, NULL,
					&decoder), ==, 0);
	if (seek)
		g_assert_cmpint(ff_decoder_seek(decoder, seek_ms), ==, 0);
	GByteArray *result = g_byte_array_new();
	gboolean first = TRUE;
	gboolean done = FALSE;

	for (guint reads = 0; reads < 10000 && !done; reads++)
	{
		FfPcm pcm;
		int ret = ff_decoder_read(decoder, &pcm);

		if (ret == AVERROR_EOF ||
		    ffaudio_policy_bounded_late_error(expected, ret, result->len,
						       bounded_bytes) ||
		    (expected->variation_bounded && bounded_bytes && ret < 0 &&
		     result->len <= bounded_bytes))
		{
			if (terminal_error)
				*terminal_error = ret;
			done = TRUE;
			break;
		}
		g_assert_cmpint(ret, ==, 0);
		g_assert_cmpint(pcm.channels, ==, expected_channels(expected));
		g_assert_cmpint(pcm.sample_rate, ==, POLICY_RATE);
		g_assert_cmpint(pcm.frames, >, 0);
		if (seek && first)
		{
			gint64 difference = ABS(pcm.position_ms - seek_ms);

			g_assert_cmpint(difference, <=,
					(gint64)expected->seek_position_slack_ms);
			first = FALSE;
		}
		append_pcm(result, &pcm);
	}
	g_assert_true(done);
	if (seek)
		g_assert_false(first);
	ff_decoder_close(decoder);
	return result;
}

static void assert_samples_close(const guint8 *actual, gsize actual_length,
				 const guint8 *expected, gsize expected_length,
				 int tolerance)
{
	g_assert_cmpuint(actual_length, <=, expected_length);
	g_assert_cmpuint(actual_length % sizeof(gint16), ==, 0);
	const gint16 *a = (const gint16 *)actual;
	const gint16 *b = (const gint16 *)expected;

	for (gsize i = 0; i < actual_length / sizeof(gint16); i++)
	{
		int difference = ABS((int)a[i] - (int)b[i]);

		if (difference > tolerance)
		{
			g_test_message("ffaudio-policy: sample %zu differs by %d", i,
				       difference);
			g_assert_cmpint(difference, <=, tolerance);
		}
	}
}

static void assert_clean_reference(AudioFixtureContext *ctx, const char *path,
				   const ExpectedFormat *expected,
				   const GByteArray *actual)
{
	GError *error = NULL;
	AudioFixtureDecoded reference = { 0 };

	g_assert_true(audio_fixture_decode(ctx, path, &reference, &error));
	g_assert_no_error(error);
	gsize slack = expected->frame_slack * sizeof(gint16);

	g_assert_cmpuint(reference.pcm->len, >=, actual->len);
	g_assert_cmpuint(reference.pcm->len - actual->len, <=, slack);
	assert_samples_close(actual->data, actual->len,
			     reference.pcm->data, reference.pcm->len, 2);
	audio_fixture_decoded_clear(&reference);
}

static void test_clean(gconstpointer data)
{
	const ExpectedFormat *expected = data;
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-policy-clean");
	GError *error = NULL;

	begin_policy_case(ctx, expected);
	g_autofree gchar *path = generate(expected, ctx, "clean",
					  expected_channels(expected), &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	FfInput *input = open_policy(expected, path);
	GByteArray *pcm = decode_policy(input, expected, FALSE, 0, NULL);

	g_assert_cmpuint(pcm->len, >=,
			 (gsize) (POLICY_FRAMES - expected->frame_slack) *
			 expected_channels(expected) * sizeof(gint16));
	assert_clean_reference(ctx, path, expected, pcm);
	g_byte_array_unref(pcm);
	ff_input_close(input);
}

static void test_seek(gconstpointer data)
{
	const ExpectedFormat *expected = data;
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-policy-seek");
	GError *error = NULL;

	begin_policy_case(ctx, expected);
	g_autofree gchar *path = generate(expected, ctx, "seek",
					  expected_channels(expected), &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	FfInput *reference_input = open_policy(expected, path);
	FfInput *sought_input = open_policy(expected, path);
	GByteArray *reference = decode_policy(reference_input, expected, FALSE, 0, NULL);
	GByteArray *sought = decode_policy(sought_input, expected, TRUE, 0, NULL);
	guint channels = expected_channels(expected);
	guint seek_slack = expected->seek_slack_frames ?
		expected->seek_slack_frames : 2048;
	const gsize sample_bytes = channels * sizeof(gint16);
	guint seek_ms = expected->seek_ms ? expected->seek_ms : POLICY_SEEK_MS;
	const gsize expected_offset = (POLICY_RATE * seek_ms / 1000) * sample_bytes;

	g_assert_cmpuint(sought->len, <=, reference->len);
	gsize offset = reference->len - sought->len;
	g_assert_cmpuint(offset, >=, expected_offset - seek_slack * sample_bytes);
	g_assert_cmpuint(offset, <=, expected_offset + seek_slack * sample_bytes);
	/* Layer III borrows bits across frames, so the first two frames
	 * decoded after a flush can differ slightly from a continuous
	 * decode; compare from the next frame on, where both paths share
	 * the same reservoir history. */
	gsize frame_skip = 0;
	int tolerance = expected->seek_tolerance ?
		expected->seek_tolerance : 2;

	if (expected->codec_id == AV_CODEC_ID_MP3)
		frame_skip = 2 * 1152 * sample_bytes;
	else if (expected->codec_id == AV_CODEC_ID_AAC)
	{
		frame_skip = 1024 * sample_bytes;
		tolerance = 128;
	}
	g_assert_cmpuint(sought->len, >, frame_skip);
	assert_samples_close(sought->data + frame_skip, sought->len - frame_skip,
			     reference->data + offset + frame_skip,
			     sought->len - frame_skip, tolerance);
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

	begin_policy_case(ctx, expected);
	g_autofree gchar *path = generate(expected, ctx, "metadata",
					  expected_channels(expected), &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	FfInput *input = open_policy(expected, path);

	if (expected->untagged)
	{
		g_assert_null(input->tags.artist);
		g_assert_null(input->tags.title);
		g_assert_null(input->tags.album);
		g_assert_cmpint(input->tags.track, ==, 0);
		g_assert_cmpint(input->tags.year, ==, 0);
	}
	else
	{
		g_assert_cmpstr(input->tags.artist, ==, "Trio");
		g_assert_cmpstr(input->tags.title, ==, "Rain");
		g_assert_cmpstr(input->tags.album, ==, "Weather");
		g_assert_cmpint(input->tags.track, ==, 3);
		g_assert_cmpint(input->tags.year, ==, 2025);
	}
	if (expected->header_duration)
	{
		/* FFmpeg 6.1 reports MP3 one frame over; 8.x is exact. */
		gint64 difference = ABS(input->duration_ms - 1000);

		g_assert_cmpint(difference, <=, (gint64)expected->duration_slack_ms);
		g_assert_cmpint(input->bitrate_bps, >, 0);
	}
	else
	{
		g_assert_cmpint(input->duration_ms, ==, -1);
		g_assert_cmpint(input->bitrate_bps, ==, -1);
	}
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
	const FfAudioFixtureFormat *fixture = ffaudio_policy_find_fixture(expected);
	g_autofree gchar *name = g_strdup_printf("trailing.%s", fixture->extension);
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), name, NULL);

	gboolean written = g_file_set_contents(path, (const gchar *)bytes->data,
					       bytes->len, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	g_test_message("ffaudio-policy: offline generated PCM; mutation=313 trailing bytes; seed=0x29; format=%s/%s",
		       expected->demuxer, expected->codec);
	g_byte_array_unref(bytes);
	return g_steal_pointer(&path);
}

static void test_variation(gconstpointer data)
{
	const ExpectedFormat *expected = data;
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-policy-variation");
	GError *error = NULL;

	begin_policy_case(ctx, expected);
	g_autofree gchar *clean = generate(expected, ctx, "clean",
					   expected_channels(expected), &error);

	g_assert_no_error(error);
	g_assert_nonnull(clean);
	g_autofree gchar *variation = make_trailing_variation(expected, ctx, clean);
	FfInput *clean_input = open_policy(expected, clean);
	FfInput *variation_input = open_policy(expected, variation);
	GByteArray *clean_pcm = decode_policy(clean_input, expected, FALSE, 0, NULL);
	int variation_error = 0;
	GByteArray *variation_pcm = decode_policy(variation_input, expected, FALSE,
						  clean_pcm->len, &variation_error);

	g_assert_cmpstr(variation_input->tags.title, ==,
			expected->untagged || expected->trailing_loses_tags ?
			NULL : "Rain");
	if (expected->variation_bounded)
	{
		gsize frame_bytes = 1536 * expected_channels(expected) *
			sizeof(gint16);

		g_assert_cmpint(variation_error, <, 0);
		g_assert_true(variation_error != AVERROR_EOF);
		g_assert_cmpuint(variation_pcm->len, <=, clean_pcm->len);
		g_assert_cmpuint(clean_pcm->len - variation_pcm->len, <=,
				 2 * frame_bytes);
		g_assert_cmpmem(variation_pcm->data, variation_pcm->len,
				clean_pcm->data, variation_pcm->len);
	}
	else
	{
		g_assert_true(variation_error == AVERROR_EOF ||
			      ffaudio_policy_bounded_late_error(expected,
				variation_error, variation_pcm->len,
				clean_pcm->len));
		g_assert_cmpuint(variation_pcm->len, ==, clean_pcm->len);
		g_assert_cmpmem(variation_pcm->data, variation_pcm->len,
				clean_pcm->data, clean_pcm->len);
	}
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

	begin_policy_case(ctx, expected);
	g_autofree gchar *path = generate(expected, ctx, "multichannel", 6, &error);

	if (!path)
	{
		/* Encoders limited to two channels cannot produce a
		 * multichannel fixture; reject a truncated file instead. */
		g_clear_error(&error);
		g_test_message("ffaudio-policy: %s cannot encode six channels; "
			       "rejection uses a truncated fixture instead",
			       expected->codec);
		g_autofree gchar *clean = generate(expected, ctx, "clean",
			expected_channels(expected), &error);

		g_assert_no_error(error);
		g_assert_nonnull(clean);
		g_autofree gchar *data = NULL;
		gsize length = 0;

		gboolean read = g_file_get_contents(clean, &data, &length, &error);

		g_assert_true(read);
		g_assert_no_error(error);
		g_assert_cmpuint(length, >, 24);
		gsize truncated_length = expected->codec_id ==
			AV_CODEC_ID_MUSEPACK7 ? 24 : 64;

		g_assert_cmpuint(length, >, truncated_length);
		const FfAudioFixtureFormat *fixture =
			ffaudio_policy_find_fixture(expected);

		g_assert_nonnull(fixture);
		g_autofree gchar *name = g_strdup_printf("truncated.%s",
							 fixture->extension);
		path = g_build_filename(audio_fixture_case_dir(ctx), name, NULL);
		gboolean written = g_file_set_contents(path, data,
						       truncated_length, &error);

		g_assert_true(written);
		g_assert_no_error(error);
	}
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
	g_autofree gchar *path = ffaudio_policy_case_path(expected, name);

	g_test_add_data_func(path, (gpointer)expected, func);
}

void ffaudio_register_policy_tests(void)
{
	ffaudio_policy_register_coverage_tests();
	for (guint i = 0; i < ffaudio_policy_expected_format_count; i++)
	{
		const ExpectedFormat *expected = &ffaudio_policy_expected_formats[i];

		for (guint j = 0; j < i; j++)
			g_assert_true(expected->codec_id !=
				      ffaudio_policy_expected_formats[j].codec_id ||
				      g_strcmp0(expected->demuxer,
						ffaudio_policy_expected_formats[j].demuxer));
		add_policy_case(expected, "clean", POLICY_CLEAN, test_clean);
		add_policy_case(expected, "seek", POLICY_SEEK, test_seek);
		add_policy_case(expected, "metadata", POLICY_METADATA, test_metadata);
		add_policy_case(expected, "variation", POLICY_VARIATION, test_variation);
		add_policy_case(expected, "rejection", POLICY_REJECTION, test_rejection);
	}
}
