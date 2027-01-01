#include "ffaudio-network-internal.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <glib/gstdio.h>
#include <libavutil/error.h>

#include "audio-fixture.h"


static void put_le16(guint8 *p, guint16 v)
{
	p[0] = v;
	p[1] = v >> 8;
}

static void put_le32(guint8 *p, guint32 v)
{
	p[0] = v;
	p[1] = v >> 8;
	p[2] = v >> 16;
	p[3] = v >> 24;
}

GByteArray *ffaudio_network_wav(guint frames, guint channels)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, channels,
						       440.0);
	gsize pcm_bytes = 0;
	gint16 *samples = audio_fixture_render_pcm(&spec, &pcm_bytes);
	GByteArray *wav = g_byte_array_new();
	guint8 header[44];

	memset(header, 0, sizeof header);
	memcpy(header, "RIFF", 4);
	put_le32(header + 4, (guint32) (pcm_bytes + 36));
	memcpy(header + 8, "WAVEfmt ", 8);
	put_le32(header + 16, 16);
	put_le16(header + 20, 1);
	put_le16(header + 22, (guint16) channels);
	put_le32(header + 24, 48000);
	put_le32(header + 28, 48000 * channels * 2);
	put_le16(header + 32, channels * 2);
	put_le16(header + 34, 16);
	memcpy(header + 36, "data", 4);
	put_le32(header + 40, (guint32) pcm_bytes);
	g_byte_array_append(wav, header, sizeof header);
	g_byte_array_append(wav, (const guint8 *) samples, pcm_bytes);
	g_free(samples);
	return wav;
}

GByteArray *ffaudio_network_mp3(guint frames)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-network-mp3");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1,
						       440.0);
	GError *error = NULL;
	g_autofree gchar *path = audio_fixture_encode_custom(
		ctx, &spec, "station.mp3", "libmp3lame",
		"-c:a libmp3lame -b:a 64k -write_xing 0 -f mp3", NULL,
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	gchar *data = NULL;
	gsize length = 0;
	gboolean read = g_file_get_contents(path, &data, &length, &error);

	g_assert_no_error(error);
	g_assert_true(read);
	return g_byte_array_new_take((guint8 *)data, length);
}

GByteArray *ffaudio_network_mp3_format_change(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-network-mp3-change");
	AudioFixturePcm first = audio_fixture_tone_clip(44100, 8 * 44100, 1,
							440.0);
	AudioFixturePcm second = audio_fixture_tone_clip(48000, 2 * 48000, 2,
							 880.0);
	const char *opts = "-c:a libmp3lame -b:a 64k -write_xing 0 "
		"-id3v2_version 0 -write_id3v1 0 -f mp3";
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "station");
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
	GByteArray *out = g_byte_array_new();

	g_byte_array_append(out, (const guint8 *) first_data, first_len);
	g_byte_array_append(out, (const guint8 *) second_data, second_len);
	g_free(first_data);
	g_free(second_data);
	return out;
}

FfHttpOptions default_options(void)
{
	FfHttpOptions options = {
		.buffer_kb = 4,
		.prebuffer_percent = 0,
		.timeout_ms = 2000,
	};

	return options;
}

gpointer open_job_thread(gpointer data)
{
	OpenJob *job = data;
	gint64 start = g_get_monotonic_time();

	job->ret = ff_input_open_url(job->url, &ffaudio_policy,
				     &job->options, &job->cancel,
				     &job->input);
	if (job->input)
		ff_input_close(job->input);
	job->elapsed_ms = (g_get_monotonic_time() - start) / 1000;
	g_atomic_int_set(&job->done, 1);
	return NULL;
}

void open_job_start(OpenJob *job, const char *url,
			   const FfHttpOptions *options)
{
	*job = (OpenJob) {
		.url = url,
		.options = *options,
	};
	job->thread = g_thread_new("open-job", open_job_thread, job);
}

void open_job_wait(OpenJob *job, guint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() + (gint64) timeout_ms * 1000;

	while (!g_atomic_int_get(&job->done))
	{
		if (g_get_monotonic_time() >= deadline)
			g_error("network open did not finish within %u ms",
				timeout_ms);
		g_usleep(1000);
	}
	g_thread_join(job->thread);
}

FfHttpServer *server_start(const FfHttpServerOptions *options)
{
	GError *error = NULL;
	FfHttpServer *server = ff_http_server_start(options, &error);

	g_assert_no_error(error);
	g_assert_nonnull(server);
	return server;
}

void check_result_success(int ret)
{
	if (ret < 0)
		g_test_message("open failed: %s", av_err2str(ret));
	g_assert_cmpint(ret, ==, 0);
}

static void test_retry(void)
{
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions server_options = {
		.body = wav->data,
		.body_len = wav->len,
	};
	FfHttpServer *server = server_start(&server_options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/retry",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();
	FfInput *input = NULL;
	int ret = ff_input_open_url(url, &ffaudio_policy, &http,
				    NULL, &input);

	check_result_success(ret);
	ff_input_close(input);
	g_assert_cmpuint(ff_http_server_requests(server), >=, 2);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(wav);
}

static void test_avio_eof(void)
{
	GByteArray *wav = ffaudio_network_wav(2400, 1);
	FfHttpServerOptions server_options = {
		.body = wav->data,
		.body_len = wav->len,
	};
	FfHttpServer *server = server_start(&server_options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/ok",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();
	http.prebuffer_percent = 25;
	FfInput *input = NULL;
	int ret = ff_input_open_url(url, &ffaudio_policy, &http,
				    NULL, &input);

	check_result_success(ret);
	FfDecoder *decoder = NULL;

	g_assert_cmpint(ff_decoder_open(input->format, input->stream_index,
					NULL, &decoder), ==, 0);
	FfPcm pcm;
	int reads = 0;

	do
	{
		ret = ff_decoder_read(decoder, &pcm);
		reads++;
	} while (ret == 0 && reads < 10000);
	g_assert_cmpint(ret, ==, AVERROR_EOF);
	ff_decoder_close(decoder);
	ff_input_close(input);
	http.disable_icy_metadata = TRUE;
	ret = ff_input_open_url(url, &ffaudio_policy, &http, NULL, &input);
	check_result_success(ret);
	gchar *last = ff_http_server_last_request(server);

	g_assert_nonnull(last);
	g_assert_null(strstr(last, "Icy-MetaData"));
	g_free(last);
	ff_input_close(input);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(wav);
}

static void test_save_stream(void)
{
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions server_options = {
		.body = wav->data,
		.body_len = wav->len,
	};
	FfHttpServer *server = server_start(&server_options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/clip.wav",
				     ff_http_server_port(server));
	gchar *dir = g_dir_make_tmp("xmms-save-stream.XXXXXX", NULL);

	g_assert_nonnull(dir);
	FfHttpOptions http = default_options();

	http.save_dir = dir;
	for (guint i = 0; i < 2; i++)
	{
		FfHttpStream *stream = NULL;
		int ret = ff_http_stream_open(url, &http, NULL, &stream);

		g_assert_cmpint(ret, ==, 0);
		guint8 buffer[512];
		int got;
		while ((got = ff_http_stream_read(stream, buffer,
						  sizeof buffer)) > 0)
			;
		g_assert_cmpint(got, ==, 0);
		ff_http_stream_destroy(stream);
	}
	g_autofree gchar *first = g_strdup_printf("%s/clip.wav", dir);
	g_autofree gchar *second = g_strdup_printf("%s/clip-1.wav", dir);
	g_autofree gchar *saved = NULL;
	gsize saved_len = 0;

	gboolean read_saved = g_file_get_contents(first, &saved, &saved_len,
						   NULL);

	g_assert_true(read_saved);
	g_assert_cmpuint(saved_len, ==, wav->len);
	g_assert_cmpmem(saved, saved_len, wav->data, wav->len);
	g_clear_pointer(&saved, g_free);
	read_saved = g_file_get_contents(second, &saved, &saved_len, NULL);
	g_assert_true(read_saved);
	g_assert_cmpuint(saved_len, ==, wav->len);
	g_assert_cmpmem(saved, saved_len, wav->data, wav->len);
	g_unlink(first);
	g_unlink(second);
	g_rmdir(dir);
	g_free(dir);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(wav);
}

static void test_local_only(void)
{
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions server_options = {
		.body = wav->data,
		.body_len = wav->len,
	};
	FfHttpServer *server = server_start(&server_options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/ok",
				     ff_http_server_port(server));
	FfInput *input = NULL;
	int ret = ff_input_open(url, &ffaudio_policy, NULL, &input);

	g_assert_cmpint(ret, <, 0);
	g_assert_null(input);
	g_assert_cmpuint(ff_http_server_requests(server), ==, 0);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(wav);
}


static void test_ogg_open_single_request(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-network-ogg");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 3 * 48000, 2,
						       440.0);
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "ogg-open");
	g_autofree gchar *path = audio_fixture_encode_custom(
		ctx, &spec, "tone.ogg", "libvorbis",
		"-c:a libvorbis -f ogg", NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autofree gchar *data = NULL;
	gsize length = 0;
	gboolean read = g_file_get_contents(path, &data, &length, &error);

	g_assert_no_error(error);
	g_assert_true(read);
	g_assert_cmpuint(length, >, 0);
	FfHttpServerOptions server_options = {
		.body = (const guint8 *)data,
		.body_len = length,
	};
	FfHttpServer *server = server_start(&server_options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/tone.ogg",
				     ff_http_server_port(server));
	FfHttpOptions http = default_options();

	http.buffer_kb = 128;
	http.prebuffer_percent = 25;
	FfInput *input = NULL;
	int ret = ff_input_open_url(url, &ffaudio_policy, &http,
				    NULL, &input);

	check_result_success(ret);
	g_assert_cmpuint(ff_http_server_requests(server), ==, 1);
	ff_input_close(input);
	ff_http_server_stop(server);
	g_free(url);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/ffaudio/network/retry", test_retry);
	g_test_add_func("/ffaudio/network/avio/eof", test_avio_eof);
	g_test_add_func("/ffaudio/network/ogg-single-request",
			test_ogg_open_single_request);
	g_test_add_func("/ffaudio/network/local-only", test_local_only);
	g_test_add_func("/ffaudio/network/save-stream", test_save_stream);
	ffaudio_register_network_tls_tests();
	ffaudio_register_network_stall_tests();
	ffaudio_register_network_radio_tests();
	ffaudio_register_network_metadata_tests();
	ffaudio_register_network_reconnect_tests();
	ffaudio_register_network_plugin_tests();
	ffaudio_register_network_radio_plugin_tests();
	ffaudio_register_network_format_transition_tests();
	ffaudio_register_network_save_tests();
	ffaudio_register_network_save_plugin_test();
	return g_test_run();
}
