#include <libavcodec/avcodec.h>
#include <string.h>
#include "test-ffaudio-policy.h"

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
static const guint8 expected_mp3_frame_mask[2] = { 0xff, 0xe6 };
static const guint8 expected_mp3_frame_header1[2] = { 0xff, 0xe2 };
static const guint8 expected_mp3_frame_header2[2] = { 0xff, 0xe4 };
static const guint8 expected_mp3_frame_header3[2] = { 0xff, 0xe6 };
static const guint8 expected_id3_header[3] = { 'I', 'D', '3' };
static const guint8 expected_id3_mask[3] = { 0xff, 0xff, 0xff };
static const guint8 expected_adts_header[2] = { 0xff, 0xf0 };
static const guint8 expected_adts_mask[2] = { 0xff, 0xf6 };
static const guint8 expected_ogg_header[5] = { 'O', 'g', 'g', 'S', 0 };
static const guint8 expected_ogg_mask[5] = { 0xff, 0xff, 0xff, 0xff, 0xff };
static const guint8 expected_mp4_mask[12] = { 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
static const guint8 expected_mp4_iso_mask[12] = { 0, 0, 0, 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xf0 };
static const guint8 expected_mp4_m4a[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'M', '4', 'A', ' ' };
static const guint8 expected_mp4_m4b[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'M', '4', 'B', ' ' };
static const guint8 expected_mp4_m4v[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'M', '4', 'V', ' ' };
static const guint8 expected_mp4_mp41[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'm', 'p', '4', '1' };
static const guint8 expected_mp4_mp42[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'm', 'p', '4', '2' };
static const guint8 expected_mp4_isom[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'i', 's', 'o', 'm' };
static const guint8 expected_mp4_dash[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'd', 'a', 's', 'h' };
static const guint8 expected_mp4_iso[12] = { 0, 0, 0, 0, 'f', 't', 'y', 'p', 'i', 's', 'o', '0' };

const ExpectedContainer ffaudio_policy_expected_containers[] = {
	{
		.demuxer = "wav", .header = expected_wav_header,
		.header_mask = expected_wav_mask, .header_size = 12,
		.probe_limit = 256 * 1024, .bounded = TRUE,
		.header_duration = TRUE, .check = FFAUDIO_CHECK_NONE,
	},
	{
		.demuxer = "flac", .header = expected_flac_header,
		.header_mask = expected_flac_mask, .header_size = 12,
		.probe_limit = 4 * 1024 * 1024, .bounded = TRUE,
		.header_duration = TRUE, .check = FFAUDIO_CHECK_NONE,
	},
	{
		.demuxer = "mp3", .header = expected_mp3_frame_header1,
		.header_mask = expected_mp3_frame_mask, .header_size = 2,
		.probe_limit = 4 * 1024 * 1024, .bounded = TRUE,
		.header_duration = TRUE, .check = FFAUDIO_CHECK_NONE,
	},
	{
		.demuxer = "mp3", .header = expected_mp3_frame_header2,
		.header_mask = expected_mp3_frame_mask, .header_size = 2,
		.probe_limit = 4 * 1024 * 1024, .bounded = TRUE,
		.header_duration = TRUE, .check = FFAUDIO_CHECK_NONE,
	},
	{
		.demuxer = "mp3", .header = expected_mp3_frame_header3,
		.header_mask = expected_mp3_frame_mask, .header_size = 2,
		.probe_limit = 4 * 1024 * 1024, .bounded = TRUE,
		.header_duration = TRUE, .check = FFAUDIO_CHECK_NONE,
	},
	{
		.demuxer = "aac", .header = expected_adts_header,
		.header_mask = expected_adts_mask, .header_size = 2,
		.probe_limit = 256 * 1024, .bounded = TRUE,
		.header_duration = FALSE, .check = FFAUDIO_CHECK_NONE,
	},
	{
		.demuxer = "aac", .header = expected_id3_header,
		.header_mask = expected_id3_mask, .header_size = 3,
		.probe_limit = 256 * 1024, .bounded = TRUE,
		.header_duration = FALSE, .check = FFAUDIO_CHECK_ID3_ADTS,
	},
	{
		.demuxer = "mp3", .header = expected_id3_header,
		.header_mask = expected_id3_mask, .header_size = 3,
		.probe_limit = 4 * 1024 * 1024, .bounded = TRUE,
		.header_duration = TRUE, .check = FFAUDIO_CHECK_NONE,
	},
	{
		.demuxer = "ogg", .header = expected_ogg_header,
		.header_mask = expected_ogg_mask, .header_size = 5,
		.probe_limit = 256 * 1024, .bounded = TRUE,
		.header_duration = TRUE, .check = FFAUDIO_CHECK_NONE,
	},
	{ .demuxer = "mov", .header = expected_mp4_m4a, .header_mask = expected_mp4_mask, .header_size = 12, .probe_limit = 0, .bounded = FALSE, .header_duration = TRUE, .check = FFAUDIO_CHECK_MP4 },
	{ .demuxer = "mov", .header = expected_mp4_m4b, .header_mask = expected_mp4_mask, .header_size = 12, .probe_limit = 0, .bounded = FALSE, .header_duration = TRUE, .check = FFAUDIO_CHECK_MP4 },
	{ .demuxer = "mov", .header = expected_mp4_m4v, .header_mask = expected_mp4_mask, .header_size = 12, .probe_limit = 0, .bounded = FALSE, .header_duration = TRUE, .check = FFAUDIO_CHECK_MP4 },
	{ .demuxer = "mov", .header = expected_mp4_mp41, .header_mask = expected_mp4_mask, .header_size = 12, .probe_limit = 0, .bounded = FALSE, .header_duration = TRUE, .check = FFAUDIO_CHECK_MP4 },
	{ .demuxer = "mov", .header = expected_mp4_mp42, .header_mask = expected_mp4_mask, .header_size = 12, .probe_limit = 0, .bounded = FALSE, .header_duration = TRUE, .check = FFAUDIO_CHECK_MP4 },
	{ .demuxer = "mov", .header = expected_mp4_isom, .header_mask = expected_mp4_mask, .header_size = 12, .probe_limit = 0, .bounded = FALSE, .header_duration = TRUE, .check = FFAUDIO_CHECK_MP4 },
	{ .demuxer = "mov", .header = expected_mp4_dash, .header_mask = expected_mp4_mask, .header_size = 12, .probe_limit = 0, .bounded = FALSE, .header_duration = TRUE, .check = FFAUDIO_CHECK_MP4 },
	{ .demuxer = "mov", .header = expected_mp4_iso, .header_mask = expected_mp4_iso_mask, .header_size = 12, .probe_limit = 0, .bounded = FALSE, .header_duration = TRUE, .check = FFAUDIO_CHECK_MP4 },
};
const guint ffaudio_policy_expected_container_count =
	G_N_ELEMENTS(ffaudio_policy_expected_containers);

const ExpectedFormat ffaudio_policy_expected_formats[] = {
	{ .codec = "pcm_u8", .demuxer = "wav", .codec_id = AV_CODEC_ID_PCM_U8,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE },
	{ .codec = "pcm_s16le", .demuxer = "wav",
	  .codec_id = AV_CODEC_ID_PCM_S16LE,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE },
	{ .codec = "pcm_s24le", .demuxer = "wav",
	  .codec_id = AV_CODEC_ID_PCM_S24LE,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE },
	{ .codec = "pcm_s32le", .demuxer = "wav",
	  .codec_id = AV_CODEC_ID_PCM_S32LE,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE },
	{ .codec = "pcm_f32le", .demuxer = "wav",
	  .codec_id = AV_CODEC_ID_PCM_F32LE,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE },
	{ .codec = "pcm_f64le", .demuxer = "wav",
	  .codec_id = AV_CODEC_ID_PCM_F64LE,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE },
	{ .codec = "pcm_alaw", .demuxer = "wav", .codec_id = AV_CODEC_ID_PCM_ALAW,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE },
	{ .codec = "pcm_mulaw", .demuxer = "wav",
	  .codec_id = AV_CODEC_ID_PCM_MULAW,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE },
	{ .codec = "flac", .demuxer = "flac", .codec_id = AV_CODEC_ID_FLAC,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE,
	  .limits = "native FLAC, 48 kHz verified; S16 exactness, 24-bit "
		    "rounding, seek, tags" },
	{ .codec = "mp3", .demuxer = "mp3", .codec_id = AV_CODEC_ID_MP3,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .duration_slack_ms = 50,
	  .limits = "MPEG-1 Layer III via libmp3lame, 48 kHz verified; CBR "
		    "and VBR (Xing) with gapless priming and padding trimmed; "
		    "FFmpeg 6.1 reports duration up to one frame over while "
		    "8.x is exact; mono and stereo; float PCM kept unquantized "
		    "until the output stage" },
	{ .codec = "vorbis", .demuxer = "ogg", .codec_id = AV_CODEC_ID_VORBIS,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .frame_slack = 1024,
	  .limits = "Ogg Vorbis via libvorbis, 48 kHz verified; mono and "
		    "stereo; S16 decode path with ReplayGain applied once "
		    "before EQ; decoded length runs up to 256 samples short "
		    "of the source because FFmpeg's Vorbis decoder drops "
		    "the final block before the last granule; Ogg Opus and "
		    "Ogg FLAC share the container signature and stay "
		    "rejected" },
	{ .codec = "aac", .demuxer = "mov", .codec_id = AV_CODEC_ID_AAC,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE, .frame_slack = 1024,
	  .limits = "MP4-family ftyp brands M4A/M4B/M4V/mp41/mp42/isom/"
		    "dash/isoN; AAC via FFmpeg encoder at 48 kHz, mono and "
		    "stereo; edit list trims priming and stream duration "
		    "trims trailing padding; MOV brand, DRM/enca/pssh/senc, "
		    "video-only and multichannel rejected" },
	{ .codec = "alac", .demuxer = "mov", .codec_id = AV_CODEC_ID_ALAC,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = TRUE,
	  .limits = "ALAC in MP4-family containers via FFmpeg encoder, "
		    "48 kHz, mono and stereo; exact lossless sample count; "
		    "MOV brand, DRM and multichannel rejected" },
	{ .codec = "aac", .demuxer = "aac", .codec_id = AV_CODEC_ID_AAC,
	  .cases = POLICY_ALL_CASES, .max_channels = 2,
	  .header_duration = FALSE,
	  .frame_slack = 2048,
	  .limits = "ADTS AAC with optional ID3v2 tag, via FFmpeg encoder "
		    "at 48 kHz, mono and stereo; no container duration or "
		    "bitrate, so both stay unknown; decoded length includes "
		    "encoder priming and padding beyond the source frames; "
		    "seek works within a frame" },
};
const guint ffaudio_policy_expected_format_count =
	G_N_ELEMENTS(ffaudio_policy_expected_formats);

const ExpectedFormat *ffaudio_policy_find_expected(
	const ExpectedFormat *formats, guint count, const char *demuxer,
	enum AVCodecID codec)
{
	for (guint i = 0; i < count; i++)
		if (formats[i].codec_id == codec &&
		    !g_strcmp0(formats[i].demuxer, demuxer))
			return &formats[i];
	return NULL;
}

const ExpectedContainer *ffaudio_policy_find_container(const char *demuxer)
{
	for (guint i = 0; i < ffaudio_policy_expected_container_count; i++)
		if (!g_strcmp0(ffaudio_policy_expected_containers[i].demuxer, demuxer))
			return &ffaudio_policy_expected_containers[i];
	return NULL;
}

const FfAudioFixtureFormat *ffaudio_policy_find_fixture(
	const ExpectedFormat *expected)
{
	for (guint i = 0; i < ffaudio_fixture_format_count; i++)
		if (!g_strcmp0(ffaudio_fixture_formats[i].codec, expected->codec) &&
		    !g_strcmp0(ffaudio_fixture_formats[i].demuxer, expected->demuxer))
			return &ffaudio_fixture_formats[i];
	return NULL;
}

gchar *ffaudio_policy_case_path(const ExpectedFormat *expected,
				const char *name)
{
	return g_strdup_printf("/ffaudio/policy/%s/%s/%s",
			       expected->demuxer, expected->codec, name);
}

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
	g_assert_false(ff_policy_accepts(policy, wav, AV_CODEC_ID_PCM_S8));
	g_assert_false(ff_policy_accepts(policy, wav, AV_CODEC_ID_FLAC));
	g_assert_false(ff_policy_accepts(policy, flac, AV_CODEC_ID_PCM_U8));
	g_assert_false(ff_policy_accepts(policy, mp3, AV_CODEC_ID_PCM_S16LE));
	g_assert_false(ff_policy_accepts(policy, mp3, AV_CODEC_ID_FLAC));
	g_assert_false(ff_policy_accepts(policy, wav, AV_CODEC_ID_MP3));
	g_assert_false(ff_policy_accepts(policy, flac, AV_CODEC_ID_MP3));
	g_assert_false(ff_policy_accepts(policy, ogg, AV_CODEC_ID_OPUS));
	g_assert_false(ff_policy_accepts(policy, ogg, AV_CODEC_ID_FLAC));
	g_assert_false(ff_policy_accepts(policy, ogg, AV_CODEC_ID_MP3));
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
