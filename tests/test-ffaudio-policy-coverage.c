#include <libavcodec/avcodec.h>
#include <string.h>
#include "test-ffaudio-policy.h"

static const FfFormatPolicy *find_production_format(
	const FfFormatPolicy *formats, guint count, const char *demuxer,
	enum AVCodecID codec)
{
	for (guint i = 0; i < count; i++)
		if (formats[i].codec == codec &&
		    !g_strcmp0(formats[i].demuxer, demuxer))
			return &formats[i];
	return NULL;
}

static const FfAudioContainerPolicy *find_production_container(
	const char *demuxer)
{
	for (guint i = 0; i < ffaudio_container_count; i++)
		if (!g_strcmp0(ffaudio_containers[i].demuxer, demuxer))
			return &ffaudio_containers[i];
	return NULL;
}

static void check_coverage(const FfPolicy *policy,
	const FfFormatPolicy *formats, guint format_count,
	const ExpectedFormat *expected_formats, guint expected_count)
{
	g_assert_true(policy->formats == formats);
	for (guint i = 0; i < ffaudio_container_count; i++)
	{
		const FfAudioContainerPolicy *actual = &ffaudio_containers[i];
		const ExpectedContainer *expected = NULL;
		guint occurrence = 0;

		for (guint j = 0; j < i; j++)
			if (!g_strcmp0(ffaudio_containers[j].demuxer,
				       actual->demuxer))
				occurrence++;
		for (guint j = 0; j < ffaudio_policy_expected_container_count;
		     j++)
		{
			if (g_strcmp0(ffaudio_policy_expected_containers[j].demuxer,
				      actual->demuxer))
				continue;
			if (occurrence-- == 0)
			{
				expected = &ffaudio_policy_expected_containers[j];
				break;
			}
		}
		if (!expected)
			g_error("unmatched production container %s", actual->demuxer);
		g_assert_cmpuint(actual->header_size, ==, expected->header_size);
		g_assert_cmpmem(actual->header, actual->header_size,
				expected->header, expected->header_size);
		g_assert_cmpmem(actual->header_mask, actual->header_size,
				expected->header_mask, expected->header_size);
		g_assert_cmpint(actual->probe_limit, ==, expected->probe_limit);
		g_assert_cmpint(actual->bounded, ==, expected->bounded);
		g_assert_cmpint(actual->header_duration, ==,
				expected->header_duration);
		if (actual->check != expected->check)
			g_error("container check mismatch for %s", actual->demuxer);
		const AVInputFormat *format = av_find_input_format(actual->demuxer);

		g_assert_nonnull(format);
		if (policy->duration_from_header)
			g_assert_cmpint(policy->duration_from_header(format), ==,
					expected->header_duration);
	}
	for (guint i = 0; i < ffaudio_policy_expected_container_count; i++)
		g_assert_nonnull(find_production_container(
			ffaudio_policy_expected_containers[i].demuxer));
	for (guint i = 0; i < format_count; i++)
	{
		const FfFormatPolicy *actual = &formats[i];
		const ExpectedFormat *expected = ffaudio_policy_find_expected(
			expected_formats, expected_count, actual->demuxer, actual->codec);

		if (!expected)
			g_error("unmatched production format %s/%s",
				actual->demuxer, avcodec_get_name(actual->codec));
		g_assert_nonnull(ffaudio_policy_find_container(actual->demuxer));
		if (actual->max_channels != expected->max_channels)
			g_error("channel limit mismatch for %s/%s",
				actual->demuxer, avcodec_get_name(actual->codec));
		for (guint j = 0; j < i; j++)
			g_assert_true(formats[i].codec != formats[j].codec ||
				      g_strcmp0(formats[i].demuxer, formats[j].demuxer));
		const AVInputFormat *format = av_find_input_format(actual->demuxer);

		g_assert_nonnull(format);
		g_assert_true(ff_policy_accepts(policy, format, actual->codec));
	}
	for (guint i = 0; i < expected_count; i++)
	{
		const ExpectedFormat *expected = &expected_formats[i];
		const FfFormatPolicy *actual = find_production_format(
			formats, format_count, expected->demuxer, expected->codec_id);

		if (!actual)
			g_error("missing production format %s/%s",
				expected->demuxer, expected->codec);
		for (guint j = 0; j < i; j++)
			g_assert_true(expected->codec_id != expected_formats[j].codec_id ||
				      g_strcmp0(expected->demuxer,
						expected_formats[j].demuxer));
		g_assert_nonnull(ffaudio_policy_find_fixture(expected));
		g_assert_true((expected->cases & (POLICY_CLEAN | POLICY_VARIATION |
						 POLICY_REJECTION)) ==
			      (POLICY_CLEAN | POLICY_VARIATION | POLICY_REJECTION));
		if (!(expected->cases & POLICY_SEEK) ||
		    !(expected->cases & POLICY_METADATA))
			g_assert_nonnull(expected->limits);
		const ExpectedContainer *container =
			ffaudio_policy_find_container(expected->demuxer);

		g_assert_nonnull(container);
		g_assert_cmpint(container->header_duration, ==,
				expected->header_duration);
	}
	g_assert_cmpuint(ffaudio_container_count, ==,
			 ffaudio_policy_expected_container_count);
	g_assert_cmpuint(format_count, ==, expected_count);
	g_assert_null(ffaudio_containers[ffaudio_container_count].demuxer);
	g_assert_null(formats[format_count].demuxer);
	const AVInputFormat *wav = av_find_input_format("wav");
	const AVInputFormat *flac = av_find_input_format("flac");
	const AVInputFormat *mp3 = av_find_input_format("mp3");
	const AVInputFormat *ogg = av_find_input_format("ogg");
	const AVInputFormat *mov = av_find_input_format("mov");
	const AVInputFormat *aac = av_find_input_format("aac");

	g_assert_nonnull(wav);
	g_assert_nonnull(flac);
	g_assert_nonnull(mp3);
	g_assert_nonnull(ogg);
	g_assert_nonnull(mov);
	g_assert_nonnull(aac);
	const AVInputFormat *aiff = av_find_input_format("aiff");
	const AVInputFormat *wv = av_find_input_format("wv");
	const AVInputFormat *mpc = av_find_input_format("mpc");
	const AVInputFormat *mpc8 = av_find_input_format("mpc8");
	const AVInputFormat *ac3 = av_find_input_format("ac3");
	const AVInputFormat *eac3 = av_find_input_format("eac3");
	const AVInputFormat *ape = av_find_input_format("ape");
	const AVInputFormat *asf = av_find_input_format("asf");

	g_assert_nonnull(aiff);
	g_assert_nonnull(wv);
	g_assert_nonnull(mpc);
	g_assert_nonnull(mpc8);
	g_assert_nonnull(ac3);
	g_assert_nonnull(eac3);
	g_assert_nonnull(ape);
	g_assert_nonnull(asf);
	g_assert_false(ff_policy_accepts(policy, wav, AV_CODEC_ID_PCM_S8));
	g_assert_false(ff_policy_accepts(policy, wav, AV_CODEC_ID_FLAC));
	g_assert_false(ff_policy_accepts(policy, flac, AV_CODEC_ID_PCM_U8));
	g_assert_false(ff_policy_accepts(policy, mp3, AV_CODEC_ID_PCM_S16LE));
	g_assert_false(ff_policy_accepts(policy, mp3, AV_CODEC_ID_FLAC));
	g_assert_false(ff_policy_accepts(policy, flac, AV_CODEC_ID_MP3));
	g_assert_true(ff_policy_accepts(policy, ogg, AV_CODEC_ID_OPUS));
	g_assert_false(ff_policy_accepts(policy, ogg, AV_CODEC_ID_FLAC));
	g_assert_false(ff_policy_accepts(policy, ogg, AV_CODEC_ID_MP3));
	g_assert_false(ff_policy_accepts(policy, wav, AV_CODEC_ID_OPUS));
	g_assert_false(ff_policy_accepts(policy, flac, AV_CODEC_ID_OPUS));
	g_assert_false(ff_policy_accepts(policy, mp3, AV_CODEC_ID_OPUS));
	g_assert_false(ff_policy_accepts(policy, flac, AV_CODEC_ID_VORBIS));
	g_assert_false(ff_policy_accepts(policy, wav, AV_CODEC_ID_VORBIS));
	g_assert_false(ff_policy_accepts(policy, mp3, AV_CODEC_ID_VORBIS));
	g_assert_true(ff_policy_accepts(policy, mov, AV_CODEC_ID_AAC));
	g_assert_true(ff_policy_accepts(policy, mov, AV_CODEC_ID_ALAC));
	g_assert_true(ff_policy_accepts(policy, aac, AV_CODEC_ID_AAC));
	g_assert_false(ff_policy_accepts(policy, aac, AV_CODEC_ID_ALAC));
	g_assert_false(ff_policy_accepts(policy, aac, AV_CODEC_ID_MP3));
	g_assert_false(ff_policy_accepts(policy, mov, AV_CODEC_ID_MP3));
	g_assert_false(ff_policy_accepts(policy, mov, AV_CODEC_ID_AC3));
	g_assert_false(ff_policy_accepts(policy, mov, AV_CODEC_ID_VORBIS));
	g_assert_false(ff_policy_accepts(policy, wav, AV_CODEC_ID_AAC));
	g_assert_false(ff_policy_accepts(policy, flac, AV_CODEC_ID_AAC));
	g_assert_true(ff_policy_accepts(policy, mp3, AV_CODEC_ID_MP1));
	g_assert_true(ff_policy_accepts(policy, mp3, AV_CODEC_ID_MP2));
	g_assert_true(ff_policy_accepts(policy, wav, AV_CODEC_ID_MP2));
	g_assert_true(ff_policy_accepts(policy, wav, AV_CODEC_ID_MP3));
	g_assert_false(ff_policy_accepts(policy, wav, AV_CODEC_ID_MP1));
	g_assert_true(ff_policy_accepts(policy, aiff, AV_CODEC_ID_PCM_S16BE));
	g_assert_false(ff_policy_accepts(policy, aiff, AV_CODEC_ID_PCM_S16LE));
	g_assert_false(ff_policy_accepts(policy, aiff, AV_CODEC_ID_MP2));
	g_assert_true(ff_policy_accepts(policy, wv, AV_CODEC_ID_WAVPACK));
	g_assert_false(ff_policy_accepts(policy, wv, AV_CODEC_ID_MP3));
	g_assert_true(ff_policy_accepts(policy, mpc, AV_CODEC_ID_MUSEPACK7));
	g_assert_false(ff_policy_accepts(policy, mpc, AV_CODEC_ID_MUSEPACK8));
	g_assert_true(ff_policy_accepts(policy, mpc8, AV_CODEC_ID_MUSEPACK8));
	g_assert_false(ff_policy_accepts(policy, mpc8, AV_CODEC_ID_MUSEPACK7));
	g_assert_true(ff_policy_accepts(policy, ac3, AV_CODEC_ID_AC3));
	g_assert_false(ff_policy_accepts(policy, ac3, AV_CODEC_ID_EAC3));
	g_assert_true(ff_policy_accepts(policy, eac3, AV_CODEC_ID_EAC3));
	g_assert_false(ff_policy_accepts(policy, eac3, AV_CODEC_ID_AC3));
	g_assert_true(ff_policy_accepts(policy, ape, AV_CODEC_ID_APE));
	g_assert_false(ff_policy_accepts(policy, ape, AV_CODEC_ID_MP3));
	g_assert_false(ff_policy_accepts(policy, ape, AV_CODEC_ID_WAVPACK));
	g_assert_false(ff_policy_accepts(policy, wav, AV_CODEC_ID_AC3));
	g_assert_true(ff_policy_accepts(policy, asf, AV_CODEC_ID_WMAV1));
	g_assert_true(ff_policy_accepts(policy, asf, AV_CODEC_ID_WMAV2));
	g_assert_false(ff_policy_accepts(policy, asf, AV_CODEC_ID_WMAPRO));
	g_assert_false(ff_policy_accepts(policy, asf, AV_CODEC_ID_WMALOSSLESS));
	g_assert_false(ff_policy_accepts(policy, asf, AV_CODEC_ID_WMAVOICE));
	g_assert_false(ff_policy_accepts(policy, asf, AV_CODEC_ID_AAC));
	g_assert_false(ff_policy_accepts(policy, asf, AV_CODEC_ID_MP3));
	g_assert_false(ff_policy_accepts(policy, wav, AV_CODEC_ID_WMAV2));
	g_assert_false(ff_policy_accepts(policy, mov, AV_CODEC_ID_WMAV2));
}

static void test_coverage(void)
{
	check_coverage(&ffaudio_policy, ffaudio_formats, ffaudio_format_count,
		       ffaudio_policy_expected_formats,
		       ffaudio_policy_expected_format_count);
}

static void test_negative_unmatched(void)
{
	if (!g_test_subprocess())
	{
		g_test_trap_subprocess(NULL, 5 * G_TIME_SPAN_SECOND, 0);
		g_test_trap_assert_failed();
		g_test_trap_assert_stderr("*unmatched production format wav/pcm_s8*");
		return;
	}
	FfFormatPolicy *formats = g_new0(FfFormatPolicy,
					 ffaudio_format_count + 2);

	memcpy(formats, ffaudio_formats,
	       (ffaudio_format_count + 1) * sizeof *formats);
	formats[ffaudio_format_count] =
		(FfFormatPolicy){ "wav", AV_CODEC_ID_PCM_S8, 2 };
	FfPolicy policy = ffaudio_policy;

	policy.formats = formats;
	check_coverage(&policy, formats, ffaudio_format_count + 1,
		       ffaudio_policy_expected_formats,
		       ffaudio_policy_expected_format_count);
	g_free(formats);
}

static void test_pair_channel_expectation(void)
{
	if (!g_test_subprocess())
	{
		g_test_trap_subprocess(NULL, 5 * G_TIME_SPAN_SECOND, 0);
		g_test_trap_assert_failed();
		g_test_trap_assert_stderr("*channel limit mismatch*");
		return;
	}
	ExpectedFormat *expected = g_new(ExpectedFormat,
					 ffaudio_policy_expected_format_count);

	memcpy(expected, ffaudio_policy_expected_formats,
	       ffaudio_policy_expected_format_count * sizeof *expected);
	expected[0].max_channels = 1;
	check_coverage(&ffaudio_policy, ffaudio_formats, ffaudio_format_count,
		       expected, ffaudio_policy_expected_format_count);
	g_free(expected);
}

static void test_identity(void)
{
	const ExpectedFormat *wav = ffaudio_policy_find_expected(
		ffaudio_policy_expected_formats,
		ffaudio_policy_expected_format_count, "wav", AV_CODEC_ID_PCM_S16LE);
	ExpectedFormat other = *wav;

	other.demuxer = "flac";
	g_assert_nonnull(ffaudio_policy_find_fixture(wav));
	g_assert_null(ffaudio_policy_find_fixture(&other));
	g_autofree gchar *wav_path = ffaudio_policy_case_path(wav, "clean");
	g_autofree gchar *other_path = ffaudio_policy_case_path(&other, "clean");

	g_assert_cmpstr(wav_path, ==, "/ffaudio/policy/wav/pcm_s16le/clean");
	g_assert_cmpstr(other_path, ==, "/ffaudio/policy/flac/pcm_s16le/clean");
	g_assert_cmpstr(wav_path, !=, other_path);
	for (guint i = 0; i < ffaudio_fixture_format_count; i++)
		for (guint j = 0; j < i; j++)
			g_assert_true(
				g_strcmp0(ffaudio_fixture_formats[i].demuxer,
					  ffaudio_fixture_formats[j].demuxer) ||
				g_strcmp0(ffaudio_fixture_formats[i].codec,
					  ffaudio_fixture_formats[j].codec));
}

void ffaudio_policy_register_coverage_tests(void)
{
	g_test_add_func("/ffaudio/policy/coverage", test_coverage);
	g_test_add_func("/ffaudio/policy/negative-unmatched",
			test_negative_unmatched);
	g_test_add_func("/ffaudio/policy/pair-channel-expectation",
			test_pair_channel_expectation);
	g_test_add_func("/ffaudio/policy/identity", test_identity);
}
