#include "Input/aac/policy.h"
#include "Input/ffmpeg/decoder.h"

#include <glib/gstdio.h>
#include <unistd.h>

static void reject(const char *path)
{
	FfInput *input = NULL;

	g_assert_cmpint(ff_input_open(path, &aac_policy, NULL, &input), <, 0);
	g_assert_null(input);
}

static void generate(const char *path, const char *options)
{
	g_autofree char *quoted = g_shell_quote(path);
	g_autofree char *command = g_strdup_printf(
		"ffmpeg -nostdin -loglevel error -y -f lavfi -i sine=r=44100:d=1 %s "
		"-metadata title=Example -metadata artist=Artist -metadata album=Album "
		"-metadata date=2025-04-12 -metadata track=3/9 -metadata genre=Jazz "
		"-metadata comment=Notes %s", options, quoted);
	int status;

	g_test_message("%s", options);
	g_assert_true(g_spawn_command_line_sync(command, NULL, NULL, &status, NULL));
	g_assert_cmpint(status, ==, 0);
}

static void check_playback(const char *path)
{
	FfInput *input = NULL;
	FfDecoder *decoder = NULL;
	FfPcm pcm;

	g_assert_cmpint(ff_input_open(path, &aac_policy, NULL, &input), ==, 0);
	AVStream *stream = input->format->streams[input->stream_index];

	g_assert_cmpint(stream->codecpar->ch_layout.nb_channels, ==, 1);
	g_assert_cmpint(stream->codecpar->sample_rate, ==, 44100);
	g_assert_cmpint(ff_decoder_open(input->format, input->stream_index, NULL, &decoder), ==, 0);
	g_assert_cmpint(ff_decoder_read(decoder, &pcm), ==, 0);
	g_assert_cmpint(pcm.channels, ==, input->channels);
	g_assert_cmpint(pcm.sample_rate, ==, input->sample_rate);
	g_assert_cmpint(pcm.frames, >, 0);
	ff_decoder_close(decoder);
	ff_input_close(input);
}

static void check_input(const char *path, enum AVCodecID codec, gboolean adts)
{
	FfInput *input = NULL;
	int ret = ff_input_open(path, &aac_policy, NULL, &input);

	if (ret < 0)
		g_test_message("probe: %s", av_err2str(ret));
	g_assert_cmpint(ret, ==, 0);
	AVFormatContext *ctx = input->format;
	AVStream *audio = ctx->streams[input->stream_index];
	AVPacket *packet = av_packet_alloc();
	AVIOContext *io = NULL;

	g_assert_cmpint(ctx->io_open(ctx, &io, path, AVIO_FLAG_READ, NULL), <, 0);
	g_assert_null(io);
	g_assert_cmpint(audio->codecpar->codec_id, ==, codec);
	g_assert_cmpint(input->sample_rate, ==, 44100);
	g_assert_cmpint(input->channels, ==, 1);
	g_assert_cmpstr(input->tags.title, ==, "Example");
	g_assert_cmpstr(input->tags.artist, ==, "Artist");
	g_assert_cmpstr(input->tags.album, ==, "Album");
	g_assert_cmpstr(input->tags.date, ==, "2025-04-12");
	g_assert_cmpint(input->tags.year, ==, 2025);
	g_assert_cmpint(input->tags.track, ==, 3);
	g_assert_cmpstr(input->tags.genre, ==, "Jazz");
	g_assert_cmpstr(input->tags.comment, ==, "Notes");
	if (adts) {
		g_assert_cmpint(input->duration_ms, ==, -1);
		g_assert_cmpint(input->bitrate_bps, ==, -1);
		g_assert_cmpint(ctx->pb->bytes_read, <=, 128 * 1024);
	} else {
		g_assert_cmpint(input->duration_ms, ==, 1000);
		g_assert_cmpint(input->bitrate_bps, >, 0);
	}
	g_assert_cmpint(av_read_frame(ctx, packet), ==, 0);
	g_assert_cmpint(packet->pts, ==, codec == AV_CODEC_ID_AAC && !adts ? -1024 : 0);
	av_packet_free(&packet);
	ff_input_close(input);
	check_playback(path);
}

static void corrupt_audio(const char *path)
{
	g_autofree char *data = NULL;
	gsize size;

	gboolean ok = g_file_get_contents(path, &data, &size, NULL);

	g_assert_true(ok);
	for (gsize i = 0; i + 68 < size; i++) {
		if (!memcmp(data + i, "mdat", 4)) {
			memset(data + i + 4, 0xff, 64);
			ok = g_file_set_contents(path, data, size, NULL);
			g_assert_true(ok);
			reject(path);
			return;
		}
	}
	g_assert_not_reached();
}

static void test_files(void)
{
	g_autofree char *dir = g_dir_make_tmp("xmms-probe-XXXXXX", NULL);
	g_autofree char *path = g_build_filename(dir, "song.aac", NULL);
	g_autofree char *cli = g_find_program_in_path("ffmpeg");
	FfCancel cancel = { 0 };
	FfInput *input = NULL;

	reject("https://example.invalid/audio.mp4");
	reject("pipe:0");
	reject("/dev/null");
	reject(dir);
	g_assert_cmpint(mkfifo(path, 0600), ==, 0);
	reject(path);
	g_assert_cmpint(g_remove(path), ==, 0);
	gboolean ok = g_file_set_contents(path, "\xff\xf1\x50\x80\x01\x7f\xfcxxx", 10, NULL);

	g_assert_true(ok);
	reject(path);
	ff_cancel_request(&cancel);
	g_assert_cmpint(ff_input_open(path, &aac_policy, &cancel, &input), ==, AVERROR_EXIT);
	g_assert_null(input);
	ff_input_close(NULL);
	if (cli) {
		generate(path, "-c:a aac -f ipod");
		check_input(path, AV_CODEC_ID_AAC, FALSE);
		corrupt_audio(path);
		/* With a program config element, the demuxer may report zero channels. */
		generate(path, "-c:a aac -aac_pce 1 -f ipod");
		check_playback(path);
		generate(path, "-c:a alac -f mp4");
		check_input(path, AV_CODEC_ID_ALAC, FALSE);
		corrupt_audio(path);
		generate(path, "-c:a aac -write_id3v2 1 -f adts");
		int result = truncate(path, 64 * 1024 * 1024);

		g_assert_cmpint(result, ==, 0);
		check_input(path, AV_CODEC_ID_AAC, TRUE);
		generate(path, "-c:a aac -f adts");
		g_assert_cmpint(ff_input_open(path, &aac_policy, NULL, &input), ==, 0);
		g_assert_null(input->tags.title);
		ff_input_close(input);
		generate(path, "-c:a aac -f mov");
		reject(path);
		generate(path, "-c:a aac -f matroska");
		reject(path);
		generate(path, "-c:a ac3 -f mp4");
		reject(path);
		generate(path, "-ac 6 -c:a aac -f mp4");
		reject(path);
		generate(path, "-ac 6 -c:a aac -f adts");
		reject(path);
		generate(path, "-f lavfi -i color=s=16x16:d=1 -c:v mpeg4 -c:a aac -f mp4");
		reject(path);
		generate(path, "-c:a aac -encryption_scheme cenc-aes-ctr "
			 "-encryption_key 00112233445566778899aabbccddeeff "
			 "-encryption_kid 00112233445566778899aabbccddeeff -f mp4");
		reject(path);
	} else {
		g_test_message("ffmpeg CLI unavailable, skipping generated files");
	}
	g_assert_cmpint(g_remove(path), ==, 0);
	g_assert_cmpint(g_rmdir(dir), ==, 0);
}

static void test_policy(void)
{
	const AVInputFormat *mov = av_find_input_format("mov");
	const AVInputFormat *adts = av_find_input_format("aac");

	g_assert_true(ff_policy_accepts(&aac_policy, mov, AV_CODEC_ID_ALAC));
	g_assert_true(ff_policy_accepts(&aac_policy, mov, AV_CODEC_ID_AAC));
	g_assert_true(ff_policy_accepts(&aac_policy, adts, AV_CODEC_ID_AAC));
	g_assert_false(ff_policy_accepts(&aac_policy, adts, AV_CODEC_ID_ALAC));
	g_assert_false(ff_policy_accepts(&aac_policy, mov, AV_CODEC_ID_MP3));
	g_assert_false(ff_policy_accepts(&aac_policy, av_find_input_format("wav"),
					 AV_CODEC_ID_AAC));
	test_files();
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/ffmpeg/probe/policy", test_policy);
	return g_test_run();
}
