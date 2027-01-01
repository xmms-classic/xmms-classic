#include "Input/ffaudio/policy.h"
#include "Input/ffmpeg/decoder.h"
#include "Input/ffmpeg/io.h"

#include <glib/gstdio.h>
#include <libavutil/common.h>
#include <string.h>
#include "audio-fixture-internal.h"

typedef struct
{
	FfIoBase base;
	const guint8 *data;
	gsize size, position;
} LiveIo;

static int live_read(void *opaque, uint8_t *buffer, int size)
{
	LiveIo *io = opaque;

	if (io->base.remaining == 0)
		return AVERROR_EOF;
	if (io->base.remaining > 0)
		size = MIN(size, (int) io->base.remaining);
	if (io->position >= io->size)
		return AVERROR_EOF;
	gsize ready = MIN((gsize) size, io->size - io->position);

	memcpy(buffer, io->data + io->position, ready);
	io->position += ready;
	if (io->base.remaining > 0)
		io->base.remaining -= (gint64) ready;
	return (int) ready;
}

static int64_t live_seek(void *opaque, int64_t offset, int whence)
{
	LiveIo *io = opaque;
	int64_t target;

	if (whence == AVSEEK_SIZE)
		return AVERROR(ENOSYS);
	whence &= ~AVSEEK_FORCE;
	switch (whence)
	{
	case SEEK_SET:
		target = offset;
		break;
	case SEEK_CUR:
		target = (int64_t) io->position + offset;
		break;
	default:
		return AVERROR(EINVAL);
	}
	if (target < 0 || (guint64) target > io->size)
		return AVERROR(EINVAL);
	io->position = (gsize) target;
	return target;
}

static void live_free(void *opaque)
{
	g_free(opaque);
}

typedef struct
{
	GString *messages;
} LogCapture;

static void capture_log(const gchar *domain, GLogLevelFlags level,
			const gchar *message, gpointer data)
{
	LogCapture *capture = data;

	(void) domain;
	(void) level;
	g_string_append_c(capture->messages, '\n');
	g_string_append(capture->messages, message);
}

static const AVInputFormat *webm_identify(AVIOContext *io, gboolean *bounded,
					  gint64 *probe_limit)
{
	static const guint8 magic[4] = { 0x1a, 0x45, 0xdf, 0xa3 };
	guint8 header[4];

	(void) probe_limit;
	if (avio_read(io, header, sizeof header) != sizeof header ||
	    memcmp(header, magic, sizeof magic) != 0)
		return NULL;
	*bounded = FALSE;
	return av_find_input_format("matroska");
}

static const AVInputFormat *ogg_identify(AVIOContext *io, gboolean *bounded,
					 gint64 *probe_limit)
{
	static const guint8 magic[5] = { 'O', 'g', 'g', 'S', 0 };
	guint8 header[5];

	if (avio_read(io, header, sizeof header) != sizeof header ||
	    memcmp(header, magic, sizeof magic) != 0)
		return NULL;
	*bounded = TRUE;
	*probe_limit = 256 * 1024;
	return av_find_input_format("ogg");
}

static const FfFormatPolicy opus_formats[] = {
	{ "matroska", AV_CODEC_ID_OPUS, 2 },
	{ NULL, AV_CODEC_ID_NONE, 0 },
};

static const FfPolicy opus_policy = {
	.formats = opus_formats,
	.identify = webm_identify,
};

static const FfFormatPolicy ogg_opus_formats[] = {
	{ "ogg", AV_CODEC_ID_OPUS, 2 },
	{ NULL, AV_CODEC_ID_NONE, 0 },
};

static gboolean ogg_header_duration(const AVInputFormat *format)
{
	return format == av_find_input_format("ogg");
}

static const FfPolicy ogg_opus_policy = {
	.formats = ogg_opus_formats,
	.identify = ogg_identify,
	.duration_from_header = ogg_header_duration,
};

static gsize find_box(const char *data, gsize length, const char *type)
{
	for (gsize i = 4; i + 4 <= length; i++)
		if (!memcmp(data + i, type, 4))
			return i;
	g_assert_not_reached();
	return 0;
}

static void put_be32(guint8 *p, guint32 value)
{
	p[0] = value >> 24;
	p[1] = (value >> 16) & 0xff;
	p[2] = (value >> 8) & 0xff;
	p[3] = value & 0xff;
}

static void test_bounds(void)
{
	const AVRational ms = { 1, 1000 };

	g_assert_cmpint(ff_metadata_duration_ms(0, ms), ==, -1);
	g_assert_cmpint(ff_metadata_duration_ms(-1, ms), ==, -1);
	g_assert_cmpint(ff_metadata_duration_ms(1, (AVRational){ 0, 1 }), ==, -1);
	g_assert_cmpint(ff_metadata_duration_ms(1, (AVRational){ 1, 0 }), ==, -1);
	g_assert_cmpint(ff_metadata_duration_ms(1, (AVRational){ -1, 1 }), ==, -1);
	g_assert_cmpint(ff_metadata_duration_ms(G_MAXINT64, ms), ==, -1);
	g_assert_cmpint(ff_metadata_duration_ms(G_MININT64, ms), ==, -1);
	g_assert_cmpint(ff_metadata_duration_ms(1, (AVRational){ G_MAXINT, 1 }),
			==, -1);
	g_assert_cmpint(ff_metadata_duration_ms(G_MAXINT, ms), ==, G_MAXINT);
	g_assert_cmpint(ff_metadata_duration_ms((gint64) G_MAXINT + 1, ms),
			==, -1);
	g_assert_cmpint(ff_metadata_duration_ms(48000, (AVRational){ 1, 48000 }),
			==, 1000);
	g_assert_cmpint(ff_metadata_format_duration_ms(0), ==, -1);
	g_assert_cmpint(ff_metadata_format_duration_ms(-1), ==, -1);
	g_assert_cmpint(ff_metadata_format_duration_ms(G_MAXINT64), ==, -1);
	g_assert_cmpint(ff_metadata_format_duration_ms(G_MININT64), ==, -1);
	g_assert_cmpint(ff_metadata_format_duration_ms(1000000), ==, 1000);
	g_assert_cmpint(ff_metadata_format_duration_ms(
		(gint64) G_MAXINT * AV_TIME_BASE / 1000), ==, G_MAXINT);
	g_assert_cmpint(ff_metadata_format_duration_ms(
		(gint64) G_MAXINT * AV_TIME_BASE / 1000 + 1000), ==, -1);
	g_assert_cmpint(ff_metadata_bitrate_bps(0), ==, -1);
	g_assert_cmpint(ff_metadata_bitrate_bps(-1), ==, -1);
	g_assert_cmpint(ff_metadata_bitrate_bps(128000), ==, 128000);
	g_assert_cmpint(ff_metadata_bitrate_bps(G_MAXINT), ==, G_MAXINT);
	g_assert_cmpint(ff_metadata_bitrate_bps((gint64) G_MAXINT + 1), ==, -1);
	g_assert_cmpint(ff_metadata_bitrate_bps(G_MAXINT64), ==, -1);
	g_assert_cmpint(ff_metadata_duration_int(0), ==, -1);
	g_assert_cmpint(ff_metadata_duration_int(-1), ==, -1);
	g_assert_cmpint(ff_metadata_duration_int(G_MININT64), ==, -1);
	g_assert_cmpint(ff_metadata_duration_int((gint64) G_MAXINT + 1), ==, -1);
	g_assert_cmpint(ff_metadata_duration_int(G_MAXINT64), ==, -1);
	g_assert_cmpint(ff_metadata_duration_int(1000), ==, 1000);
	g_assert_cmpint(ff_metadata_duration_int(G_MAXINT), ==, G_MAXINT);
	g_assert_cmpint(ff_metadata_bitrate_int(0), ==, -1);
	g_assert_cmpint(ff_metadata_bitrate_int(-1), ==, -1);
	g_assert_cmpint(ff_metadata_bitrate_int(G_MININT64), ==, -1);
	g_assert_cmpint(ff_metadata_bitrate_int((gint64) G_MAXINT + 1), ==, -1);
	g_assert_cmpint(ff_metadata_bitrate_int(G_MAXINT64), ==, -1);
	g_assert_cmpint(ff_metadata_bitrate_int(128000), ==, 128000);
	g_assert_cmpint(ff_metadata_bitrate_int(G_MAXINT), ==, G_MAXINT);
}

static void test_malformed_headers(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffmpeg-probe-bounds");
	AudioFixturePcm spec = audio_fixture_tone_clip(44100, 44100, 1, 440.0);
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "malformed");
	g_autofree gchar *clean = audio_fixture_encode_custom(
		ctx, &spec, "clean.m4a", "aac", "-c:a aac -f ipod", NULL,
		&error);
	g_assert_no_error(error);
	g_autofree gchar *data = NULL;
	gsize length = 0;

	gboolean loaded = g_file_get_contents(clean, &data, &length, &error);

	g_assert_true(loaded);
	g_assert_no_error(error);
	gsize mdhd = find_box(data, length, "mdhd");
	guint8 *modified = g_memdup2(data, length);
	FfInput *input = NULL;

	put_be32(modified + mdhd + 16, 1000);
	put_be32(modified + mdhd + 20, 0xffffffffU);
	g_autofree gchar *long_path = g_build_filename(
		audio_fixture_case_dir(ctx), "long.m4a", NULL);

	gboolean written = g_file_set_contents(long_path, modified, length,
					       &error);

	g_assert_true(written);
	g_assert_no_error(error);
	g_assert_cmpint(ff_input_open(long_path, &ffaudio_policy, NULL, &input),
			==, 0);
	g_assert_cmpint(input->duration_ms, ==, -1);
	ff_input_close(input);
	put_be32(modified + mdhd + 16, 0x7fffffffU);
	put_be32(modified + mdhd + 20, 1);
	g_autofree gchar *rate_path = g_build_filename(
		audio_fixture_case_dir(ctx), "rate.m4a", NULL);

	written = g_file_set_contents(rate_path, modified, length, &error);
	g_assert_true(written);
	g_assert_no_error(error);
	g_assert_cmpint(ff_input_open(rate_path, &ffaudio_policy, NULL, &input),
			==, 0);
	g_assert_cmpint(input->duration_ms, ==, -1);
	g_assert_cmpint(input->bitrate_bps, ==, -1);
	ff_input_close(input);
	g_free(modified);
}

static void test_live_unknown_duration(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffmpeg-probe-live");
	AudioFixturePcm spec = audio_fixture_tone_clip(44100, 44100, 1, 440.0);
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "live");
	g_autofree gchar *path = audio_fixture_encode_custom(
		ctx, &spec, "live.aac", "aac", "-c:a aac -f adts", NULL,
		&error);
	g_assert_no_error(error);
	g_autofree gchar *data = NULL;
	gsize length = 0;

	gboolean loaded = g_file_get_contents(path, &data, &length, &error);
	g_assert_true(loaded);
	g_assert_no_error(error);
	LiveIo *live = g_new0(LiveIo, 1);

	live->data = (const guint8 *) data;
	live->size = length;
	uint8_t *buffer = av_malloc(FF_IO_BUFFER);
	AVIOContext *io = buffer ? avio_alloc_context(
		buffer, FF_IO_BUFFER, 0, live, live_read, NULL, live_seek) : NULL;

	g_assert_nonnull(io);
	FfInput *input = NULL;
	int ret = ff_input_open_io(io, &ffaudio_policy, NULL, live_free, &input);

	g_assert_cmpint(ret, ==, 0);
	g_assert_cmpint(input->duration_ms, ==, -1);
	g_assert_cmpint(input->bitrate_bps, ==, -1);
	g_assert_cmpint(input->sample_rate, ==, 44100);
	g_assert_cmpint(input->channels, ==, 1);
	FfDecoder *decoder = NULL;
	FfPcm pcm;

	g_assert_cmpint(ff_decoder_open(input->format, input->stream_index, NULL,
					&decoder), ==, 0);
	g_assert_cmpint(ff_decoder_read(decoder, &pcm), ==, 0);
	g_assert_cmpint(pcm.position_ms, ==, 0);
	g_assert_cmpint(pcm.frames, >, 0);
	ff_decoder_close(decoder);
	ff_input_close(input);
}

static void check_opus_probe_timing(const char *name, const char *options,
				    const FfPolicy *policy)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffmpeg-probe-opus");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 440.0);
	GError *error = NULL;

	audio_fixture_begin_case(ctx, name);
	g_autofree gchar *path = audio_fixture_encode_custom(
		ctx, &spec, name, "libopus", options, NULL, &error);
	g_assert_no_error(error);
	LogCapture capture = { .messages = g_string_new(NULL) };
	guint handler = g_log_set_handler(
		NULL, G_LOG_LEVEL_DEBUG | G_LOG_LEVEL_WARNING |
		      G_LOG_LEVEL_MESSAGE | G_LOG_LEVEL_INFO,
		capture_log, &capture);
	FfInput *input = NULL;
	int ret = ff_input_open(path, policy, NULL, &input);

	g_log_remove_handler(NULL, handler);
	g_assert_null(strstr(capture.messages->str,
			     "Could not update timestamps for skipped samples"));
	g_string_free(capture.messages, TRUE);
	g_assert_cmpint(ret, ==, 0);
	g_assert_cmpint(input->sample_rate, ==, 48000);
	g_assert_cmpint(input->channels, ==, 1);
	AVStream *stream = input->format->streams[input->stream_index];

	g_assert_cmpint(stream->codecpar->initial_padding, ==, 312);
	g_assert_cmpint(input->duration_ms, >=, 998);
	g_assert_cmpint(input->duration_ms, <=, 1002);
	FfDecoder *decoder = NULL;
	FfPcm pcm;
	int first_frames = 0;
	guint64 frames = 0;

	g_assert_cmpint(ff_decoder_open(input->format, input->stream_index, NULL,
					&decoder), ==, 0);
	while ((ret = ff_decoder_read(decoder, &pcm)) == 0)
	{
		if (!frames)
		{
			g_assert_cmpint(pcm.position_ms, ==, 0);
			first_frames = pcm.frames;
			g_assert_cmpint(first_frames, >, 0);
			g_assert_cmpint(first_frames, <, 960);
		}
		frames += pcm.frames;
	}
	g_assert_cmpint(ret, ==, AVERROR_EOF);
	g_assert_cmpuint(frames, ==, 48000);
	g_assert_cmpint(input->duration_ms - (gint64) (frames * 1000 / 48000),
			>=, -2);
	g_assert_cmpint(input->duration_ms - (gint64) (frames * 1000 / 48000),
			<=, 2);
	ff_decoder_close(decoder);
	ff_input_close(input);
}

static void test_opus_probe_timing(void)
{
	check_opus_probe_timing("skip.webm",
		"-ac 1 -c:a libopus -b:a 64k -f webm", &opus_policy);
	check_opus_probe_timing("skip.ogg",
		"-ac 1 -c:a libopus -b:a 64k -f opus", &ogg_opus_policy);
}

void register_ffmpeg_probe_bounds_tests(void)
{
	g_test_add_func("/ffmpeg/probe/bounds", test_bounds);
	g_test_add_func("/ffmpeg/probe/bounds/malformed",
			test_malformed_headers);
	g_test_add_func("/ffmpeg/probe/bounds/live", test_live_unknown_duration);
	g_test_add_func("/ffmpeg/probe/bounds/opus-timing", test_opus_probe_timing);
}
