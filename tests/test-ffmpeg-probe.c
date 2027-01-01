#include "Input/ffaudio/policy.h"
#include "Input/ffmpeg/decoder.h"

#include <glib/gstdio.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "audio-fixture-internal.h"
#include "tag-fixture.h"
void register_ffmpeg_probe_bounds_tests(void);

static void reject(const char *path)
{
	FfInput *input = NULL;
	g_assert_cmpint(ff_input_open(path, &ffaudio_policy, NULL, &input), <, 0);
	g_assert_null(input);
}

static gchar *generate(AudioFixtureContext *ctx, const char *name,
		       const char *options, const char *encoder)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(44100, 44100, 1, 440.0);
	GError *error = NULL;

	audio_fixture_begin_case(ctx, name);
	gchar *path = audio_fixture_encode_custom(
		ctx, &spec, name, encoder, options,
		"-metadata title=Example -metadata artist=Artist "
		"-metadata album=Album -metadata date=2025-04-12 "
		"-metadata track=3/9 -metadata genre=Jazz "
		"-metadata comment=Notes", &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	return path;
}

static gchar *generate_video(AudioFixtureContext *ctx, const char *name)
{
	const char *dir = audio_fixture_case_dir(ctx);
	gchar *path = g_build_filename(dir, name, NULL);
	gchar *argv[] = {
		"ffmpeg", "-nostdin", "-loglevel", "error", "-y",
		"-f", "lavfi", "-i", "sine=r=44100:d=1",
		"-f", "lavfi", "-i", "color=s=16x16:d=1",
		"-c:v", "mpeg4", "-c:a", "aac", "-f", "mp4", path, NULL
	};
	GError *error = NULL;

	g_assert_true(audio_fixture_run_command(argv, NULL, NULL, &error));
	g_assert_no_error(error);
	return path;
}

static void check_playback(const char *path)
{
	FfInput *input = NULL;
	FfDecoder *decoder = NULL;
	FfPcm pcm;

	g_assert_cmpint(ff_input_open(path, &ffaudio_policy, NULL, &input), ==, 0);
	AVStream *stream = input->format->streams[input->stream_index];

	g_assert_cmpint(stream->codecpar->ch_layout.nb_channels, ==, 1);
	g_assert_cmpint(stream->codecpar->sample_rate, ==, 44100);
	g_assert_cmpint(ff_decoder_open(input->format, input->stream_index, NULL, &decoder), ==, 0);
	g_assert_cmpint(ff_decoder_read(decoder, &pcm), ==, 0);
	g_assert_cmpint(pcm.channels, ==, input->channels);
	g_assert_cmpint(pcm.sample_rate, ==, input->sample_rate);
	g_assert_cmpint(pcm.frames, >, 0);
	g_assert_cmpint(pcm.position_ms, ==, 0);
	ff_decoder_close(decoder);
	ff_input_close(input);
}

static void check_input(const char *path, enum AVCodecID codec, gboolean adts)
{
	FfInput *input = NULL;
	int ret = ff_input_open(path, &ffaudio_policy, NULL, &input);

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

static gsize find_box(const char *data, gsize length, const char *type)
{
	for (gsize i = 0; i + 4 <= length; i++)
		if (!memcmp(data + i, type, 4) && i >= 4)
			return i;
	g_assert_not_reached();
	return 0;
}

static gchar *halve_timescale(AudioFixtureContext *ctx, const char *clean)
{
	GError *error = NULL;
	g_autofree gchar *data = NULL;
	gsize length = 0;

	gboolean read = g_file_get_contents(clean, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	gsize mdhd = find_box(data, length, "mdhd");
	gsize stts = find_box(data, length, "stts");
	gsize elst = find_box(data, length, "elst");
	guint32 timescale = tag_fixture_be32((guint8 *)data + mdhd + 16);
	guint32 duration = tag_fixture_be32((guint8 *)data + mdhd + 20);
	guint32 entries = tag_fixture_be32((guint8 *)data + stts + 8);
	guint32 media_time = tag_fixture_be32((guint8 *)data + elst + 16);

	g_assert_cmpuint(timescale, ==, 44100);
	g_assert_cmpuint(entries, >, 0);
	tag_fixture_put_be32((guint8 *)data + mdhd + 16, timescale / 2);
	tag_fixture_put_be32((guint8 *)data + mdhd + 20, duration / 2);
	tag_fixture_put_be32((guint8 *)data + elst + 16, media_time / 2);
	for (guint32 i = 0; i < entries; i++)
	{
		guint32 delta = tag_fixture_be32((guint8 *)data + stts + 16 + i * 8);

		tag_fixture_put_be32((guint8 *)data + stts + 16 + i * 8, delta / 2);
	}
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), "timed.m4a", NULL);

	gboolean written = g_file_set_contents(path, data, length, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	return g_strdup(path);
}
static gchar *write_mp4_variant(AudioFixtureContext *ctx, const char *clean,
				const char *name, gboolean missing_mdhd)
{
	g_autofree gchar *data = NULL;
	gsize length = 0;
	gboolean ok = g_file_get_contents(clean, &data, &length, NULL);
	g_assert_true(ok);
	gsize mdhd = find_box(data, length, "mdhd");
	if (missing_mdhd)
		memcpy(data + mdhd, "free", 4);
	else
		tag_fixture_put_be32((guint8 *)data + mdhd + 16, 0);
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), name, NULL);
	ok = g_file_set_contents(path, data, length, NULL);
	g_assert_true(ok);
	return g_strdup(path);
}
static int open_capturing_stderr(const char *path, FfInput **out,
				 gchar **console)
{
	gchar *stderr_path = NULL;
	gint fd = g_file_open_tmp("xmms-ffmpeg-stderr-XXXXXX", &stderr_path, NULL);
	int saved = dup(STDERR_FILENO);
	g_assert_cmpint(fd, >=, 0);
	g_assert_cmpint(saved, >=, 0);
	fflush(stderr);
	int result = dup2(fd, STDERR_FILENO);
	g_assert_cmpint(result, >=, 0);
	close(fd);
	int ret = ff_input_open(path, &ffaudio_policy, NULL, out);
	fflush(stderr);
	result = dup2(saved, STDERR_FILENO);
	g_assert_cmpint(result, >=, 0);
	close(saved);
	gboolean read = g_file_get_contents(stderr_path, console, NULL, NULL);
	g_assert_true(read);
	g_assert_cmpint(g_remove(stderr_path), ==, 0);
	g_free(stderr_path);
	return ret;
}
static void test_log_routing(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffmpeg-probe-log");
	FfInput *input = NULL;
	g_autofree gchar *console = NULL;
	g_unsetenv("G_MESSAGES_DEBUG");
	g_autofree gchar *clean = generate(ctx, "clean.m4a",
					   "-c:a aac -f ipod", "aac");
	g_autofree gchar *missing = write_mp4_variant(ctx, clean, "missing.m4a", TRUE);
	g_autofree gchar *zero = write_mp4_variant(ctx, clean, "zero.m4a", FALSE);
	int ret = open_capturing_stderr(missing, &input, &console);
	g_assert_cmpint(ret, ==, 0);
	g_assert_cmpstr(console, ==, "");
	g_assert_cmpstr(input->tags.title, ==, "Example");
	g_assert_cmpint(input->duration_ms, ==, -1);
	ff_input_close(input);
	check_playback(missing);
	g_test_expect_message(NULL, G_LOG_LEVEL_DEBUG, "*timescale not set*");
	g_assert_cmpint(ff_input_open(missing, &ffaudio_policy, NULL, &input), ==, 0);
	g_test_assert_expected_messages();
	ff_input_close(input);
	g_test_expect_message(NULL, G_LOG_LEVEL_DEBUG,
			      "*Invalid mdhd time scale 0*");
	ret = ff_input_open(zero, &ffaudio_policy, NULL, &input);
	g_test_assert_expected_messages();
	g_assert_cmpint(ret, ==, 0);
	/* missing.m4a has no mdhd and no resolvable duration; zero.m4a
	 * still reports the mvhd fallback duration. */
	g_assert_cmpint(input->duration_ms, ==, 1000);
	ff_input_close(input);
}

static void test_timescale(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffmpeg-probe-timescale");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "timescale");
	g_autofree gchar *clean = generate(ctx, "clean.m4a",
					   "-c:a aac -f ipod", "aac");
	g_autofree gchar *path = halve_timescale(ctx, clean);
	FfInput *input = NULL;
	FfDecoder *decoder = NULL;
	FfPcm pcm;

	g_assert_cmpint(ff_input_open(path, &ffaudio_policy, NULL, &input), ==, 0);
	AVStream *audio = input->format->streams[input->stream_index];

	g_assert_cmpint(audio->time_base.num, ==, 1);
	g_assert_cmpint(audio->time_base.den, ==, 22050);
	g_assert_cmpint(input->sample_rate, ==, 44100);
	g_assert_cmpint(input->channels, ==, 1);
	g_assert_cmpint(input->duration_ms, ==, 1000);
	g_assert_cmpstr(input->tags.title, ==, "Example");
	g_assert_cmpint(ff_decoder_open(input->format, input->stream_index, NULL,
					&decoder), ==, 0);
	g_assert_cmpint(ff_decoder_read(decoder, &pcm), ==, 0);
	g_assert_cmpint(pcm.position_ms, ==, 0);
	g_assert_cmpint(pcm.sample_rate, ==, 44100);
	g_assert_cmpint(ff_decoder_seek(decoder, 500), ==, 0);
	g_assert_cmpint(ff_decoder_read(decoder, &pcm), ==, 0);
	g_assert_cmpint(pcm.position_ms, ==, 500);
	ff_decoder_close(decoder);
	ff_input_close(input);
}

static gchar *generate_attached(AudioFixtureContext *ctx, const char *name)
{
	const char *dir = audio_fixture_case_dir(ctx);
	g_autofree gchar *cover = g_build_filename(dir, "cover.png", NULL);
	g_autofree gchar *path = g_build_filename(dir, name, NULL);
	gchar *cover_argv[] = {
		"ffmpeg", "-nostdin", "-loglevel", "error", "-y",
		"-f", "lavfi", "-i", "color=c=red:s=16x16:d=1",
		"-frames:v", "1", cover, NULL
	};
	gchar *argv[] = {
		"ffmpeg", "-nostdin", "-loglevel", "error", "-y",
		"-f", "lavfi", "-i", "sine=r=44100:d=1",
		"-i", cover, "-map", "0:a", "-map", "1:v",
		"-c:a", "aac", "-c:v", "png", "-disposition:v", "attached_pic",
		"-metadata", "title=Example", "-f", "ipod", path, NULL
	};
	GError *error = NULL;

	g_assert_true(audio_fixture_run_command(cover_argv, NULL, NULL, &error));
	g_assert_no_error(error);
	g_assert_true(audio_fixture_run_command(argv, NULL, NULL, &error));
	g_assert_no_error(error);
	return g_strdup(path);
}

static void test_extra_policy(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffmpeg-probe-extra");
	FfInput *input = NULL;

	audio_fixture_begin_case(ctx, "m4v-audio");
	g_autofree gchar *audio_m4v = generate(
		ctx, "audio.m4v", "-c:a aac -brand M4V -f ipod", "aac");

	check_input(audio_m4v, AV_CODEC_ID_AAC, FALSE);
	audio_fixture_begin_case(ctx, "m4v-video");
	g_autofree gchar *dir = g_strdup(audio_fixture_case_dir(ctx));
	g_autofree gchar *video = g_build_filename(dir, "video.m4v", NULL);
	gchar *video_argv[] = {
		"ffmpeg", "-nostdin", "-loglevel", "error", "-y",
		"-f", "lavfi", "-i", "color=c=red:s=16x16:d=0.5",
		"-c:v", "mpeg4", "-brand", "M4V", "-f", "ipod", video, NULL
	};
	GError *error = NULL;

	g_assert_true(audio_fixture_run_command(video_argv, NULL, NULL, &error));
	g_assert_no_error(error);
	reject(video);
	audio_fixture_begin_case(ctx, "attached");
	g_autofree gchar *art = generate_attached(ctx, "art.m4a");

	g_assert_cmpint(ff_input_open(art, &ffaudio_policy, NULL, &input), ==, 0);
	AVStream *selected =
		input->format->streams[input->stream_index];

	g_assert_cmpint(selected->codecpar->codec_id, ==, AV_CODEC_ID_AAC);
	g_assert_cmpint(selected->codecpar->codec_type, ==,
			AVMEDIA_TYPE_AUDIO);
	ff_input_close(input);
	check_playback(art);
	audio_fixture_begin_case(ctx, "streams");
	g_autofree gchar *stream_dir = g_strdup(audio_fixture_case_dir(ctx));
	g_autofree gchar *mixed = g_build_filename(stream_dir, "mixed.m4a", NULL);
	gchar *mixed_argv[] = {
		"ffmpeg", "-nostdin", "-loglevel", "error", "-y",
		"-f", "lavfi", "-i", "sine=r=44100:d=1",
		"-f", "lavfi", "-i", "sine=r=44100:d=1",
		"-map", "0:a", "-map", "1:a",
		"-c:a:0", "ac3", "-c:a:1", "aac", "-f", "mp4", mixed, NULL
	};
	g_assert_true(audio_fixture_run_command(mixed_argv, NULL, NULL, &error));
	g_assert_no_error(error);
	g_assert_cmpint(ff_input_open(mixed, &ffaudio_policy, NULL, &input), ==, 0);
	g_assert_cmpint(input->stream_index, ==, 1);
	g_assert_cmpint(input->format->streams[input->stream_index]->codecpar->
			codec_id, ==, AV_CODEC_ID_AAC);
	ff_input_close(input);
	check_playback(mixed);
}

static void test_files(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffmpeg-probe");
	FfCancel cancel = { 0 };
	FfInput *input = NULL;
	audio_fixture_begin_case(ctx, "local-only");
	g_autofree char *dir = g_strdup(audio_fixture_case_dir(ctx));
	g_autofree char *fifo = g_build_filename(dir, "pipe.aac", NULL);

	reject("https://example.invalid/audio.mp4");
	reject("pipe:0");
	reject("/dev/null");
	reject(dir);
	g_assert_cmpint(mkfifo(fifo, 0600), ==, 0);
	reject(fifo);
	g_assert_cmpint(g_remove(fifo), ==, 0);
	g_autofree char *malformed = g_build_filename(dir, "song.aac", NULL);
	gboolean ok = g_file_set_contents(malformed, "\xff\xf1\x50\x80\x01\x7f\xfcxxx", 10, NULL);
	g_assert_true(ok);
	reject(malformed);
	ff_cancel_request(&cancel);
	g_assert_cmpint(ff_input_open(malformed, &ffaudio_policy, &cancel, &input), ==, AVERROR_EXIT);
	g_assert_null(input);
	ff_input_close(NULL);

	g_autofree char *path = generate(ctx, "song.aac", "-c:a aac -f ipod", "aac");
	check_input(path, AV_CODEC_ID_AAC, FALSE);
	corrupt_audio(path);

	/* With a program config element, the demuxer may report zero channels. */
	g_clear_pointer(&path, g_free);
	path = generate(ctx, "pce.m4a", "-c:a aac -aac_pce 1 -f ipod", "aac");
	check_playback(path);

	g_clear_pointer(&path, g_free);
	path = generate(ctx, "song.m4a", "-c:a alac -f mp4", "alac");
	check_input(path, AV_CODEC_ID_ALAC, FALSE);
	corrupt_audio(path);

	g_clear_pointer(&path, g_free);
	path = generate(ctx, "tagged.aac", "-c:a aac -write_id3v2 1 -f adts", "aac");
	int truncated = truncate(path, 64 * 1024 * 1024);
	g_assert_cmpint(truncated, ==, 0);
	check_input(path, AV_CODEC_ID_AAC, TRUE);

	g_clear_pointer(&path, g_free);
	path = generate(ctx, "plain.aac", "-c:a aac -f adts", "aac");
	g_assert_cmpint(ff_input_open(path, &ffaudio_policy, NULL, &input), ==, 0);
	g_assert_null(input->tags.title);
	ff_input_close(input);

	g_clear_pointer(&path, g_free);
	path = generate(ctx, "song.mov", "-c:a aac -f mov", "aac");
	reject(path);

	g_clear_pointer(&path, g_free);
	path = generate(ctx, "song.mkv", "-c:a aac -f matroska", "aac");
	reject(path);

	g_clear_pointer(&path, g_free);
	path = generate(ctx, "ac3.m4a", "-c:a ac3 -f mp4", "ac3");
	reject(path);

	audio_fixture_begin_case(ctx, "multichannel-mp4");
	{
		AudioFixturePcm stereo = audio_fixture_tone_clip(44100, 44100, 2, 440.0);
		GError *error = NULL;

		g_autofree gchar *multi = audio_fixture_encode_custom(
			ctx, &stereo, "multi.m4a", "aac",
			"-ac 6 -c:a aac -f mp4", NULL, &error);
		g_assert_no_error(error);
		g_assert_nonnull(multi);
		reject(multi);
	}

	audio_fixture_begin_case(ctx, "multichannel-adts");
	{
		AudioFixturePcm stereo = audio_fixture_tone_clip(44100, 44100, 2, 440.0);
		GError *error = NULL;

		g_autofree gchar *multi = audio_fixture_encode_custom(
			ctx, &stereo, "multi.aac", "aac",
			"-ac 6 -c:a aac -f adts", NULL, &error);
		g_assert_no_error(error);
		g_assert_nonnull(multi);
		reject(multi);
	}

	audio_fixture_begin_case(ctx, "video");
	g_clear_pointer(&path, g_free);
	path = generate_video(ctx, "video.mp4");
	reject(path);

	g_clear_pointer(&path, g_free);
	path = generate(ctx, "drm.m4a", "-c:a aac -encryption_scheme cenc-aes-ctr "
		"-encryption_key 00112233445566778899aabbccddeeff "
		"-encryption_kid 00112233445566778899aabbccddeeff -f mp4", "aac");
	reject(path);
}

static void test_policy(void)
{
	const AVInputFormat *mov = av_find_input_format("mov");
	const AVInputFormat *adts = av_find_input_format("aac");

	g_assert_true(ff_policy_accepts(&ffaudio_policy, mov, AV_CODEC_ID_ALAC));
	g_assert_true(ff_policy_accepts(&ffaudio_policy, mov, AV_CODEC_ID_AAC));
	g_assert_true(ff_policy_accepts(&ffaudio_policy, adts, AV_CODEC_ID_AAC));
	g_assert_false(ff_policy_accepts(&ffaudio_policy, adts, AV_CODEC_ID_ALAC));
	g_assert_false(ff_policy_accepts(&ffaudio_policy, mov, AV_CODEC_ID_MP3));
	g_assert_false(ff_policy_accepts(&ffaudio_policy, av_find_input_format("wav"),
					 AV_CODEC_ID_AAC));
	test_files();
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/ffmpeg/probe/policy", test_policy);
	g_test_add_func("/ffmpeg/probe/timescale", test_timescale);
	g_test_add_func("/ffmpeg/probe/log-routing", test_log_routing);
	g_test_add_func("/ffmpeg/probe/extra-policy", test_extra_policy);
	register_ffmpeg_probe_bounds_tests();
	return g_test_run();
}
