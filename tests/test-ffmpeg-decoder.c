#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libswresample/swresample.h>
#include <glib/gstdio.h>
#include "Input/ffmpeg/decoder.h"
#include "audio-fixture-internal.h"

static char *fixture_alac(AudioFixtureContext *ctx)
{
	audio_fixture_begin_case(ctx, "alac");
	const char *dir = audio_fixture_case_dir(ctx);
	gchar *path = g_build_filename(dir, "stereo.m4a", NULL);
	gchar *argv[] = {
		"ffmpeg", "-nostdin", "-v", "error", "-f", "lavfi", "-i",
		"aevalsrc=(1000.75+mod(n\\,1000))/32768|-2000.25/32768:s=48000:d=2",
		"-c:a", "alac", "-sample_fmt", "s32p", path, NULL
	};
	GError *error = NULL;

	g_assert_true(audio_fixture_run_command(argv, NULL, NULL, &error));
	g_assert_no_error(error);
	return path;
}

static char *fixture_aac(AudioFixtureContext *ctx, gboolean raw)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 98304, 1, 375.0);
	GError *error = NULL;

	audio_fixture_begin_case(ctx, raw ? "aac-adts" : "aac-m4a");
	gchar *path = audio_fixture_encode_verified(
		ctx, &spec,
		raw ? AUDIO_FIXTURE_FORMAT_ADTS_AAC :
		      AUDIO_FIXTURE_FORMAT_M4A_AAC,
		raw ? "mono.aac" : "mono.m4a", NULL, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	return path;
}

static AVFormatContext *open_format(const char *path, FfCancel *cancel)
{
	AVFormatContext *format = avformat_alloc_context();

	g_assert_nonnull(format);
	format->interrupt_callback = (AVIOInterruptCB){ ff_interrupted, cancel };
	g_assert_cmpint(avformat_open_input(&format, path, NULL, NULL), ==, 0);
	g_assert_cmpint(avformat_find_stream_info(format, NULL), >=, 0);
	return format;
}

static void check_seek(FfDecoder *decoder, int ms, FfPcm *pcm)
{
	g_assert_cmpint(ff_decoder_seek(decoder, ms), ==, 0);
	g_assert_cmpint(ff_decoder_read(decoder, pcm), ==, 0);
	g_assert_cmpint(pcm->position_ms, ==, ms);
	g_assert_cmpint(pcm->frames, >, 0);
}

static void check_alac(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffmpeg-decoder-alac");
	g_autofree char *path = fixture_alac(ctx);
	AVFormatContext *format = open_format(path, NULL);
	FfDecoder *decoder;
	FfPcm pcm;
	int count = 0, ret;

	g_assert_cmpint(format->streams[0]->codecpar->bits_per_raw_sample, ==, 24);
	g_assert_cmpint(ff_decoder_open(format, 0, NULL, &decoder), ==, 0);
	while ((ret = ff_decoder_read(decoder, &pcm)) == 0)
	{
		g_assert_cmpint(pcm.channels, ==, 2);
		g_assert_cmpint(pcm.sample_rate, ==, 48000);
		g_assert_cmpint(pcm.position_ms, ==, (count + 24) / 48);
		g_assert_cmpint(ff_pcm_bytes(&pcm), ==, pcm.frames * 4);
		for (int i = 0; i < pcm.frames; i++, count++)
		{
			g_assert_cmpint(pcm.samples[i * 2], ==, 1001 + count % 1000);
			g_assert_cmpint(pcm.samples[i * 2 + 1], ==, -2000);
		}
	}
	g_assert_cmpint(ret, ==, AVERROR_EOF);
	g_assert_cmpint(count, ==, 96000);
	check_seek(decoder, 1173, &pcm);
	g_assert_cmpint(pcm.samples[0], ==, 1001 + (1173 * 48) % 1000);
	check_seek(decoder, 0, &pcm);
	g_assert_cmpint(pcm.samples[0], ==, 1001);
	format->pb->error = AVERROR(EIO);
	while ((ret = ff_decoder_read(decoder, &pcm)) == 0)
		;
	g_assert_cmpint(ret, ==, AVERROR(EIO));
	ff_decoder_close(decoder);
	avformat_close_input(&format);
}

static void check_aac(gboolean raw)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffmpeg-decoder-aac");
	g_autofree char *path = fixture_aac(ctx, raw);
	AVFormatContext *format = open_format(path, NULL);
	FfDecoder *decoder;
	FfPcm pcm;
	int count = 0, ret;

	g_assert_cmpint(ff_decoder_open(format, 0, NULL, &decoder), ==, 0);
	check_seek(decoder, 1537, &pcm);
	g_assert_cmpint(pcm.samples[0], >, 1500);
	check_seek(decoder, 0, &pcm);
	do
	{
		g_assert_cmpint(pcm.channels, ==, 1);
		g_assert_cmpint(pcm.sample_rate, ==, 48000);
		g_assert_cmpint(pcm.position_ms, ==, (count + 24) / 48);
		g_assert_cmpint(pcm.frames, >, 32);
		if (!raw && count == 0)
			g_assert_cmpint(pcm.samples[32], >, 1500);
		if (count == 1024)
			g_assert_cmpint(pcm.samples[32], >, 3000);
		count += pcm.frames;
	} while ((ret = ff_decoder_read(decoder, &pcm)) == 0);
	g_assert_cmpint(ret, ==, AVERROR_EOF);
	g_assert_cmpint(count, ==, 98304 + (raw ? 1024 : 0));
	g_assert_cmpint(ff_decoder_read(decoder, &pcm), ==, AVERROR_EOF);
	check_seek(decoder, 713, &pcm);
	g_assert_cmpint(pcm.samples[0], >, 1500);
	ff_decoder_close(decoder);
	avformat_close_input(&format);
}


static char *fixture_opus(AudioFixtureContext *ctx, const char *name,
			  const char *format)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 440.0);
	GError *error = NULL;

	audio_fixture_begin_case(ctx, name);
	g_autofree gchar *options = g_strdup_printf(
		"-ac 1 -c:a libopus -b:a 64k -f %s", format);
	gchar *path = audio_fixture_encode_custom(ctx, &spec, name, "libopus",
						  options, NULL, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	return path;
}

static void check_opus_skip(const char *format)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffmpeg-decoder-opus");
	g_autofree char *name = g_strdup_printf("skip.%s", format);
	g_autofree char *path = fixture_opus(ctx, name, format);
	AVFormatContext *fmt = open_format(path, NULL);
	FfDecoder *decoder;
	FfPcm pcm;
	int ret, first_frames = 0, count = 0;

	g_assert_cmpint(ff_decoder_open(fmt, 0, NULL, &decoder), ==, 0);
	while ((ret = ff_decoder_read(decoder, &pcm)) == 0)
	{
		g_assert_cmpint(pcm.position_ms, >=, 0);
		if (first_frames == 0)
		{
			g_assert_cmpint(pcm.position_ms, ==, 0);
			first_frames = pcm.frames;
			g_assert_cmpint(first_frames, >, 0);
			g_assert_cmpint(first_frames, <, 960);
		}
		count += pcm.frames;
	}
	g_assert_cmpint(ret, ==, AVERROR_EOF);
	g_assert_cmpint(count, ==, 48000);
	g_assert_cmpint(ff_decoder_seek(decoder, 0), ==, 0);
	g_assert_cmpint(ff_decoder_read(decoder, &pcm), ==, 0);
	g_assert_cmpint(pcm.position_ms, ==, 0);
	g_assert_cmpint(pcm.frames, ==, first_frames);
	count = pcm.frames;
	while ((ret = ff_decoder_read(decoder, &pcm)) == 0)
		count += pcm.frames;
	g_assert_cmpint(ret, ==, AVERROR_EOF);
	g_assert_cmpint(count, ==, 48000);
	check_seek(decoder, 500, &pcm);
	ff_decoder_close(decoder);
	avformat_close_input(&fmt);
}

static void check_aac_delay(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffmpeg-decoder-aac-delay");
	AudioFixturePcm spec = {
		.sample_rate = 48000,
		.frames = 48000,
		.channels = 1,
		.channel = { { .wave = AUDIO_FIXTURE_IMPULSE,
			       .amplitude = 0.5, .impulse_frame = 4000 } },
	};
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "delay");
	g_autofree gchar *path = audio_fixture_encode_custom(
		ctx, &spec, "delay.m4a", "aac",
		"-ac 1 -c:a aac -b:a 128k -f ipod", NULL, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	AVFormatContext *fmt = open_format(path, NULL);
	FfDecoder *decoder;
	FfPcm pcm;
	int ret, count = 0, peak = -1, peak_value = 0;

	g_assert_cmpint(ff_decoder_open(fmt, 0, NULL, &decoder), ==, 0);
	while ((ret = ff_decoder_read(decoder, &pcm)) == 0)
	{
		for (int i = 0; i < pcm.frames; i++)
		{
			int value = ABS((int) pcm.samples[i]);
			if (value > peak_value)
			{
				peak_value = value;
				peak = count + i;
			}
		}
		count += pcm.frames;
	}
	g_assert_cmpint(ret, ==, AVERROR_EOF);
	g_assert_cmpint(count, ==, 48000);
	g_assert_cmpint(peak_value, >, 1000);
	g_assert_cmpint(ABS(peak - 4000), <, 256);
	ff_decoder_close(decoder);
	avformat_close_input(&fmt);
}

static void check_aac_io_error(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffmpeg-decoder-aac-eio");
	g_autofree char *path = fixture_aac(ctx, FALSE);
	AVFormatContext *format = open_format(path, NULL);
	FfDecoder *decoder;
	FfPcm pcm;
	int ret;

	g_assert_cmpint(ff_decoder_open(format, 0, NULL, &decoder), ==, 0);
	g_assert_cmpint(ff_decoder_read(decoder, &pcm), ==, 0);
	format->pb->error = AVERROR(EIO);
	while ((ret = ff_decoder_read(decoder, &pcm)) == 0)
		;
	g_assert_cmpint(ret, ==, AVERROR(EIO));
	ff_decoder_close(decoder);
	avformat_close_input(&format);
}

static void check_mpeg_format_change(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffmpeg-decoder-mpeg-change");
	AudioFixturePcm first = audio_fixture_tone_clip(44100, 8 * 44100, 1,
							440.0);
	AudioFixturePcm second = audio_fixture_tone_clip(48000, 2 * 48000, 2,
							 880.0);
	const char *opts = "-c:a libmp3lame -b:a 64k -write_xing 0 "
		"-id3v2_version 0 -write_id3v1 0 -f mp3";
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "change");
	g_autofree gchar *first_path = audio_fixture_encode_custom(
		ctx, &first, "first.mp3", "libmp3lame", opts, NULL, &error);
	g_assert_no_error(error);
	g_autofree gchar *second_path = audio_fixture_encode_custom(
		ctx, &second, "second.mp3", "libmp3lame", opts, NULL, &error);
	g_assert_no_error(error);
	gchar *first_data = NULL, *second_data = NULL;
	gsize first_len = 0, second_len = 0;

	gboolean read_first = g_file_get_contents(first_path, &first_data,
						  &first_len, &error);
	g_assert_no_error(error);
	g_assert_true(read_first);
	gboolean read_second = g_file_get_contents(second_path, &second_data,
						   &second_len, &error);
	g_assert_no_error(error);
	g_assert_true(read_second);
	GByteArray *body = g_byte_array_new();

	g_byte_array_append(body, (const guint8 *) first_data, first_len);
	g_byte_array_append(body, (const guint8 *) second_data, second_len);
	g_free(first_data);
	g_free(second_data);
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), "change.mp3", NULL);

	gboolean wrote = g_file_set_contents(path,
					      (const gchar *) body->data,
					      (gssize) body->len, &error);
	g_assert_no_error(error);
	g_assert_true(wrote);
	g_byte_array_unref(body);
	AVFormatContext *format = open_format(path, NULL);
	FfDecoder *decoder;
	FfPcm pcm;
	int ret, count = 0, first_frames = 0, second_frames = 0;

	g_assert_cmpint(ff_decoder_open(format, 0, NULL, &decoder), ==, 0);
	while ((ret = ff_decoder_read(decoder, &pcm)) == 0)
	{
		if (pcm.sample_rate == 44100 && pcm.channels == 1)
			first_frames++;
		if (pcm.sample_rate == 48000 && pcm.channels == 2)
			second_frames++;
		count += pcm.frames;
	}
	g_assert_cmpint(ret, ==, AVERROR_EOF);
	g_assert_cmpint(first_frames, >, 0);
	g_assert_cmpint(second_frames, >, 0);
	g_assert_cmpint(count, >, 400000);
	ff_decoder_close(decoder);
	avformat_close_input(&format);
}

static void check_mpeg_rate_drop_seek(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffmpeg-decoder-mpeg-drop-seek");
	AudioFixturePcm first = audio_fixture_tone_clip(48000, 4 * 48000, 1,
							440.0);
	AudioFixturePcm second = audio_fixture_tone_clip(44100, 3 * 44100, 2,
							 880.0);
	const char *opts = "-c:a libmp3lame -b:a 64k -write_xing 0 "
		"-id3v2_version 0 -write_id3v1 0 -f mp3";
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "drop-seek");
	g_autofree gchar *first_path = audio_fixture_encode_custom(
		ctx, &first, "first.mp3", "libmp3lame", opts, NULL, &error);
	g_assert_no_error(error);
	g_autofree gchar *second_path = audio_fixture_encode_custom(
		ctx, &second, "second.mp3", "libmp3lame", opts, NULL, &error);
	g_assert_no_error(error);
	gchar *first_data = NULL, *second_data = NULL;
	gsize first_len = 0, second_len = 0;

	gboolean read_ok = g_file_get_contents(first_path, &first_data,
					       &first_len, &error);
	g_assert_no_error(error);
	g_assert_true(read_ok);
	read_ok = g_file_get_contents(second_path, &second_data,
				      &second_len, &error);
	g_assert_no_error(error);
	g_assert_true(read_ok);
	GByteArray *body = g_byte_array_new();

	g_byte_array_append(body, (const guint8 *) first_data, first_len);
	g_byte_array_append(body, (const guint8 *) second_data, second_len);
	g_free(first_data);
	g_free(second_data);
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), "drop.mp3", NULL);

	gboolean written = g_file_set_contents(path, (gchar *) body->data,
					       (gssize) body->len, &error);
	g_assert_no_error(error);
	g_assert_true(written);
	g_byte_array_unref(body);
	AVFormatContext *format = open_format(path, NULL);
	FfDecoder *decoder;
	FfPcm pcm;

	g_assert_cmpint(ff_decoder_open(format, 0, NULL, &decoder), ==, 0);
	g_assert_cmpint(ff_decoder_read(decoder, &pcm), ==, 0);
	g_assert_cmpint(pcm.sample_rate, ==, 48000);
	g_assert_cmpint(ff_decoder_seek(decoder, 6900), ==, 0);
	g_assert_cmpint(ff_decoder_read(decoder, &pcm), ==, 0);
	g_assert_cmpint(pcm.sample_rate, ==, 44100);
	g_assert_cmpint(pcm.channels, ==, 2);
	g_assert_cmpint(pcm.position_ms, >=, 6900);
	g_assert_cmpint(pcm.frames, >, 0);
	gint total = pcm.frames;
	int ret;

	while ((ret = ff_decoder_read(decoder, &pcm)) == 0)
		total += pcm.frames;
	g_assert_cmpint(ret, ==, AVERROR_EOF);
	g_assert_cmpint(total, >, 0);
	ff_decoder_close(decoder);
	avformat_close_input(&format);
}

static void test_pcm(void)
{
	FfPcm pcm = { .frames = 1023, .channels = 2 };

	g_assert_cmpuint(avformat_version(), >=, AV_VERSION_INT(60, 16, 100));
	g_assert_cmpuint(avcodec_version(), >=, AV_VERSION_INT(60, 31, 102));
	g_assert_cmpuint(avutil_version(), >=, AV_VERSION_INT(58, 29, 100));
	g_assert_cmpuint(swresample_version(), >=, AV_VERSION_INT(4, 12, 100));
	g_assert_cmpint(ff_pcm_bytes(&pcm), ==, 4092);
	pcm.channels = 1;
	g_assert_cmpint(ff_pcm_bytes(&pcm), ==, 2046);
	pcm.channels = 3;
	g_assert_cmpint(ff_pcm_bytes(&pcm), ==, AVERROR(EINVAL));
	check_alac();
	check_aac(FALSE);
	check_aac(TRUE);
	check_aac_io_error();
	check_opus_skip("webm");
	check_opus_skip("ogg");
	check_aac_delay();
	check_mpeg_format_change();
	check_mpeg_rate_drop_seek();
}

static void test_cancel(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffmpeg-decoder-cancel");
	FfCancel cancel = { 0 };
	AVIOInterruptCB callback = { ff_interrupted, &cancel };

	g_assert_false(callback.callback(callback.opaque));
	ff_cancel_request(&cancel);
	g_assert_true(callback.callback(callback.opaque));
	g_assert_false(ff_interrupted(NULL));

	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 98304, 1, 375.0);
	audio_fixture_begin_case(ctx, "cancel");
	GError *error = NULL;
	g_autofree gchar *path = audio_fixture_encode_verified(
		ctx, &spec, AUDIO_FIXTURE_FORMAT_M4A_AAC, "cancel.m4a",
		NULL, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	for (int i = 0; i < 4; i++)
	{
		FfCancel token = { 0 };
		AVFormatContext *format = open_format(path, &token);
		FfDecoder *decoder;
		FfPcm pcm;

		g_assert_cmpint(ff_decoder_open(format, -1, &token, &decoder), ==, AVERROR(EINVAL));
		g_assert_null(decoder);
		g_assert_cmpint(ff_decoder_open(format, 0, &token, &decoder), ==, 0);
		g_assert_cmpint(ff_decoder_read(decoder, &pcm), ==, 0);
		ff_cancel_request(&token);
		g_assert_cmpint(ff_decoder_read(decoder, &pcm), ==, AVERROR_EXIT);
		g_assert_cmpint(ff_decoder_seek(decoder, 0), ==, AVERROR_EXIT);
		ff_decoder_close(decoder);
		g_assert_cmpint(ff_decoder_open(format, 0, &token, &decoder), ==, AVERROR_EXIT);
		g_assert_null(decoder);
		ff_decoder_close(decoder);
		avformat_close_input(&format);
	}
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/ffmpeg/decoder/pcm", test_pcm);
	g_test_add_func("/ffmpeg/decoder/cancel", test_cancel);
	return g_test_run();
}
