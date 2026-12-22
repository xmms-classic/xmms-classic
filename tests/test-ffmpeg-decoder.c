#include <libavcodec/avcodec.h>
#include <libswresample/swresample.h>
#include <glib/gstdio.h>
#include "Input/ffmpeg/decoder.h"

static char *fixture(const char *name, gboolean lossless)
{
	GError *error = NULL;
	g_autofree char *dir = g_dir_make_tmp("xmms-decoder-XXXXXX", &error);
	char *path;
	int status;

	g_assert_no_error(error);
	path = g_build_filename(dir, name, NULL);
	char *args[] = {
		"ffmpeg", "-nostdin", "-v", "error", "-f", "lavfi", "-i",
		lossless ? "aevalsrc=(1000.75+mod(n\\,1000))/32768|-2000.25/32768:s=48000:d=2"
			 : "sine=frequency=375:sample_rate=48000:duration=2.048",
		"-c:a", lossless ? "alac" : "aac",
		"-sample_fmt", lossless ? "s32p" : "fltp", path, NULL
	};

	g_spawn_sync(NULL, args, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL,
		     NULL, NULL, &status, &error);
	g_assert_no_error(error);
	g_spawn_check_wait_status(status, &error);
	g_assert_no_error(error);
	return path;
}

static void remove_fixture(char *path)
{
	g_autofree char *dir = g_path_get_dirname(path);

	g_assert_cmpint(g_remove(path), ==, 0);
	g_assert_cmpint(g_rmdir(dir), ==, 0);
	g_free(path);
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
	char *path = fixture("stereo.m4a", TRUE);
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
	remove_fixture(path);
}

static void check_aac(gboolean raw)
{
	char *path = fixture(raw ? "mono.aac" : "mono.m4a", FALSE);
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
	remove_fixture(path);
}

static gboolean have_ffmpeg(void)
{
	g_autofree char *exe = g_find_program_in_path("ffmpeg");

	if (!exe)
		g_test_skip("Generating audio fixtures requires ffmpeg");
	return exe != NULL;
}

static void test_pcm(void)
{
	FfPcm pcm = { .frames = 1023, .channels = 2 };

	g_assert_cmpuint(avcodec_version(), >=, AV_VERSION_INT(60, 0, 0));
	g_assert_cmpuint(swresample_version(), >=, AV_VERSION_INT(4, 10, 0));
	g_assert_cmpint(ff_pcm_bytes(&pcm), ==, 4092);
	pcm.channels = 1;
	g_assert_cmpint(ff_pcm_bytes(&pcm), ==, 2046);
	pcm.channels = 3;
	g_assert_cmpint(ff_pcm_bytes(&pcm), ==, AVERROR(EINVAL));
	if (!have_ffmpeg())
		return;
	check_alac();
	check_aac(FALSE);
	check_aac(TRUE);
}

static void test_cancel(void)
{
	FfCancel cancel = { 0 };
	AVIOInterruptCB callback = { ff_interrupted, &cancel };

	g_assert_false(callback.callback(callback.opaque));
	ff_cancel_request(&cancel);
	g_assert_true(callback.callback(callback.opaque));
	g_assert_false(ff_interrupted(NULL));
	if (!have_ffmpeg())
		return;

	char *path = fixture("cancel.m4a", FALSE);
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
	remove_fixture(path);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/ffmpeg/decoder/pcm", test_pcm);
	g_test_add_func("/ffmpeg/decoder/cancel", test_cancel);
	return g_test_run();
}
