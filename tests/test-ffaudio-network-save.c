#include <string.h>
#include <unistd.h>
#include <glib/gstdio.h>
#include <libxmms/configfile.h>

#include "ffaudio-network-common.h"
#include "ffaudio-network-internal.h"
#include "input-harness.h"

static gchar *config_file(void)
{
	static gchar *dir;

	if (!dir)
	{
		dir = g_dir_make_tmp("xmms-ffaudio-save.XXXXXX", NULL);
		g_assert_nonnull(dir);
		g_setenv("XMMS_USER_DIR", dir, TRUE);
	}
	return g_build_filename(dir, "config", NULL);
}

static void write_save_config(const char *dir)
{
	g_autofree gchar *path = config_file();
	ConfigFile *cfg = xmms_cfg_new();

	xmms_cfg_write_int(cfg, "ffaudio", "http_buffer_size", 4);
	xmms_cfg_write_int(cfg, "ffaudio", "http_prebuffer", 10);
	xmms_cfg_write_boolean(cfg, "ffaudio", "save_http_stream", TRUE);
	xmms_cfg_write_string(cfg, "ffaudio", "save_http_path", dir);
	g_assert_true(xmms_cfg_write_file(cfg, path));
	xmms_cfg_free(cfg);
}

static void wait_playback_end(InputPlugin *plugin, guint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;
	int time;

	while ((time = plugin->get_time()) >= 0)
	{
		if (g_get_monotonic_time() >= deadline)
			g_error("playback timed out at %d ms", time);
		g_usleep(1000);
	}
	g_assert_cmpint(time, ==, -1);
}

static void test_plugin_save_stream(void)
{
	g_autofree gchar *config = config_file();

	g_unlink(config);
	GByteArray *wav = ffaudio_network_wav(24000, 1);
	FfHttpServerOptions server_options = {
		.body = wav->data,
		.body_len = wav->len,
	};
	FfHttpServer *server = ff_http_server_start(&server_options, NULL);
	g_autofree gchar *url = g_strdup_printf(
		"http://127.0.0.1:%u/saved.wav", ff_http_server_port(server));
	gchar *dir = g_dir_make_tmp("xmms-plugin-save.XXXXXX", NULL);

	g_assert_nonnull(dir);
	write_save_config(dir);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->play_file(url);
	wait_playback_end(plugin, 5000);
	plugin->stop();
	g_assert_cmpint(audio.opens, ==, 1);
	g_autofree gchar *path = g_build_filename(dir, "saved.wav", NULL);
	g_autofree gchar *saved = NULL;
	gsize saved_len = 0;

	gboolean read_saved = g_file_get_contents(path, &saved, &saved_len,
						   NULL);

	g_assert_true(read_saved);
	g_assert_cmpuint(saved_len, ==, wav->len);
	g_assert_cmpmem(saved, saved_len, wav->data, wav->len);
	g_unlink(path);
	g_rmdir(dir);
	g_free(dir);
	g_unlink(config);
	input_harness_close();
	ff_http_server_stop(server);
	g_byte_array_unref(wav);
}

static GByteArray *pattern_body(gsize size)
{
	GByteArray *body = g_byte_array_new();

	for (gsize i = 0; i < size; i++)
	{
		guint8 value = (guint8)(i % 251);

		g_byte_array_append(body, &value, 1);
	}
	return body;
}

static void read_all(FfHttpStream *stream, GByteArray *out)
{
	guint8 buffer[256];
	int got;

	while ((got = ff_http_stream_read(stream, buffer,
					  sizeof buffer)) > 0)
		g_byte_array_append(out, buffer, (guint) got);
	g_assert_cmpint(got, ==, 0);
}

static void read_exact(FfHttpStream *stream, GByteArray *out, gsize size)
{
	guint8 buffer[256];

	while (out->len < size)
	{
		gsize want = MIN(sizeof buffer, size - out->len);
		int got = ff_http_stream_read(stream, buffer, (int) want);

		g_assert_cmpint(got, >, 0);
		g_byte_array_append(out, buffer, (guint) got);
	}
}

static void check_saved_file(const char *dir, const char *name,
			     const guint8 *first, gsize first_len,
			     const guint8 *second, gsize second_len)
{
	g_autofree gchar *path = g_build_filename(dir, name, NULL);
	g_autofree gchar *saved = NULL;
	gsize saved_len = 0;

	gboolean read_saved = g_file_get_contents(path, &saved, &saved_len,
						   NULL);

	g_assert_true(read_saved);
	g_assert_cmpuint(saved_len, ==, first_len + second_len);
	g_assert_cmpmem(saved, first_len, first, first_len);
	if (second_len)
		g_assert_cmpmem(saved + first_len, second_len, second,
				second_len);
	g_unlink(path);
}

static void test_save_stream_buffered_seek(void)
{
	GByteArray *body = pattern_body(3000);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/seek.wav",
				     ff_http_server_port(server));
	gchar *dir = g_dir_make_tmp("xmms-save-seek.XXXXXX", NULL);
	FfHttpOptions http = default_options();

	g_assert_nonnull(dir);
	http.save_dir = dir;
	FfHttpStream *stream = NULL;

	g_assert_cmpint(ff_http_stream_open(url, &http, NULL, &stream), ==, 0);
	GByteArray *head = g_byte_array_new();

	read_exact(stream, head, 512);
	g_assert_cmpmem(head->data, head->len, body->data, 512);
	g_assert_cmpint(ff_http_stream_seek(stream, 2048, SEEK_SET), ==,
			2048);
	GByteArray *tail = g_byte_array_new();

	read_all(stream, tail);
	g_assert_cmpmem(tail->data, tail->len, body->data + 2048, 952);
	g_assert_cmpint(ff_http_stream_seek(stream, 500, SEEK_SET), ==, 500);
	GByteArray *reread = g_byte_array_new();

	read_all(stream, reread);
	g_assert_cmpuint(reread->len, ==, 2500);
	check_saved_file(dir, "seek.wav", body->data, 512,
			 body->data + 2048, 952);
	ff_http_stream_destroy(stream);
	g_byte_array_unref(reread);
	g_byte_array_unref(tail);
	g_byte_array_unref(head);
	g_rmdir(dir);
	g_free(dir);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(body);
}

static void test_save_stream_backward_seek(void)
{
	GByteArray *body = pattern_body(3000);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/rewind.wav",
				     ff_http_server_port(server));
	gchar *dir = g_dir_make_tmp("xmms-save-rewind.XXXXXX", NULL);
	FfHttpOptions http = default_options();

	g_assert_nonnull(dir);
	http.save_dir = dir;
	FfHttpStream *stream = NULL;

	g_assert_cmpint(ff_http_stream_open(url, &http, NULL, &stream), ==, 0);
	GByteArray *head = g_byte_array_new();

	read_exact(stream, head, 1000);
	g_assert_cmpint(ff_http_stream_seek(stream, 500, SEEK_SET), ==, 500);
	GByteArray *tail = g_byte_array_new();

	read_all(stream, tail);
	g_assert_cmpuint(tail->len, ==, 2500);
	g_assert_cmpmem(tail->data, tail->len, body->data + 500, 2500);
	check_saved_file(dir, "rewind.wav", body->data, body->len, NULL, 0);
	ff_http_stream_destroy(stream);
	g_byte_array_unref(tail);
	g_byte_array_unref(head);
	g_rmdir(dir);
	g_free(dir);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(body);
}

static void test_save_stream_range_seek(void)
{
	GByteArray *body = pattern_body(12000);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/range.wav",
				     ff_http_server_port(server));
	gchar *dir = g_dir_make_tmp("xmms-save-range.XXXXXX", NULL);
	FfHttpOptions http = default_options();

	g_assert_nonnull(dir);
	http.save_dir = dir;
	FfHttpStream *stream = NULL;

	g_assert_cmpint(ff_http_stream_open(url, &http, NULL, &stream), ==, 0);
	GByteArray *head = g_byte_array_new();

	read_exact(stream, head, 1000);
	g_assert_cmpint(ff_http_stream_seek(stream, 8000, SEEK_SET), ==, 8000);
	GByteArray *middle = g_byte_array_new();

	read_exact(stream, middle, 1000);
	g_assert_cmpint(ff_http_stream_seek(stream, 0, SEEK_SET), ==, 0);
	GByteArray *rest = g_byte_array_new();

	read_all(stream, rest);
	g_assert_cmpuint(rest->len, ==, 12000);
	g_autofree gchar *expected = g_malloc(5000);

	memcpy(expected, body->data, 1000);
	memcpy(expected + 1000, body->data + 8000, 4000);
	check_saved_file(dir, "range.wav", (const guint8 *)expected, 5000,
			 NULL, 0);
	ff_http_stream_destroy(stream);
	g_byte_array_unref(rest);
	g_byte_array_unref(middle);
	g_byte_array_unref(head);
	g_rmdir(dir);
	g_free(dir);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(body);

	GByteArray *ignored = pattern_body(12000);
	FfHttpServerOptions ignore_options = {
		.body = ignored->data,
		.body_len = ignored->len,
		.ignore_range = TRUE,
	};
	FfHttpServer *ignore_server = server_start(&ignore_options);
	gchar *ignore_url = g_strdup_printf(
		"http://127.0.0.1:%u/ignore-range.wav",
		ff_http_server_port(ignore_server));
	FfHttpOptions ignore_http = default_options();
	FfHttpStream *ignore_stream = NULL;

	g_assert_cmpint(ff_http_stream_open(ignore_url, &ignore_http, NULL,
					    &ignore_stream), ==, 0);
	GByteArray *prefix = g_byte_array_new();
	read_exact(ignore_stream, prefix, 1000);
	g_assert_cmpmem(prefix->data, prefix->len, ignored->data, 1000);
	g_assert_cmpint(ff_http_stream_seek(ignore_stream, 8000, SEEK_SET),
			==, 8000);
	GByteArray *mid2 = g_byte_array_new();
	read_exact(ignore_stream, mid2, 500);
	g_assert_cmpmem(mid2->data, mid2->len, ignored->data + 8000,
			500);
	g_assert_cmpint(ff_http_stream_seek(ignore_stream, 8200, SEEK_SET),
			==, 8200);
	GByteArray *back = g_byte_array_new();
	read_exact(ignore_stream, back, 100);
	g_assert_cmpmem(back->data, back->len, ignored->data + 8200, 100);
	g_assert_cmpint(ff_http_stream_seek(ignore_stream, 9000, SEEK_SET),
			==, 9000);
	GByteArray *forward = g_byte_array_new();
	read_exact(ignore_stream, forward, 300);
	g_assert_cmpmem(forward->data, forward->len, ignored->data + 9000,
			300);
	ff_http_stream_destroy(ignore_stream);
	ff_http_server_stop(ignore_server);
	g_byte_array_unref(forward);
	g_byte_array_unref(back);
	g_byte_array_unref(mid2);
	g_byte_array_unref(prefix);
	g_free(ignore_url);
	g_byte_array_unref(ignored);
}

static void test_save_stream_reconnect(void)
{
	GByteArray *body = pattern_body(1000);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
		.icy_metaint = 4096,
		.stall_after = 400,
	};
	FfHttpServer *server = server_start(&options);
	gchar *url = g_strdup_printf(
		"http://127.0.0.1:%u/reconnect-continue",
		ff_http_server_port(server));
	gchar *dir = g_dir_make_tmp("xmms-save-reconnect.XXXXXX", NULL);
	FfHttpOptions http = default_options();

	g_assert_nonnull(dir);
	http.save_dir = dir;
	FfHttpStream *stream = NULL;

	g_assert_cmpint(ff_http_stream_open(url, &http, NULL, &stream), ==, 0);
	GByteArray *read = g_byte_array_new();

	read_all(stream, read);
	g_assert_cmpmem(read->data, read->len, body->data, body->len);
	g_assert_cmpuint(ff_http_server_requests(server), ==, 2);
	check_saved_file(dir, "reconnect-continue.stream", body->data,
			 body->len, NULL, 0);
	ff_http_stream_destroy(stream);
	g_byte_array_unref(read);
	g_rmdir(dir);
	g_free(dir);
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(body);
}

void ffaudio_register_network_save_tests(void)
{
	g_test_add_func("/ffaudio/network/save-stream-buffered-seek",
			test_save_stream_buffered_seek);
	g_test_add_func("/ffaudio/network/save-stream-backward-seek",
			test_save_stream_backward_seek);
	g_test_add_func("/ffaudio/network/save-stream-range-seek",
			test_save_stream_range_seek);
	g_test_add_func("/ffaudio/network/save-stream-reconnect",
			test_save_stream_reconnect);
}

void ffaudio_register_network_save_plugin_test(void)
{
	g_test_add_func("/ffaudio/network/plugin/save-stream",
			test_plugin_save_stream);
}
