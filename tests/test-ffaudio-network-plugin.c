#include <string.h>
#include <unistd.h>
#include <glib/gstdio.h>
#include <libxmms/configfile.h>

#include "ffaudio-http-fixture.h"
#include "ffaudio-network-common.h"
#include "input-harness.h"

static gchar *config_dir(void)
{
	static gchar *dir;

	if (!dir)
	{
		dir = g_dir_make_tmp("xmms-ffaudio-network.XXXXXX", NULL);
		g_assert_nonnull(dir);
		g_setenv("XMMS_USER_DIR", dir, TRUE);
	}
	return dir;
}

static gchar *config_path(void)
{
	return g_build_filename(config_dir(), "config", NULL);
}

typedef struct
{
	gboolean use_proxy;
	guint proxy_port;
	gint buffer_kb;
	gint prebuffer;
} TestConfig;

static void write_config(const TestConfig *config)
{
	gchar *path = config_path();
	ConfigFile *cfg = xmms_cfg_new();

	if (config->buffer_kb > 0)
		xmms_cfg_write_int(cfg, "ffaudio", "http_buffer_size",
				   config->buffer_kb);
	if (config->prebuffer >= 0)
		xmms_cfg_write_int(cfg, "ffaudio", "http_prebuffer",
				   config->prebuffer);
	if (config->use_proxy)
	{
		xmms_cfg_write_boolean(cfg, "ffaudio", "use_proxy", TRUE);
		xmms_cfg_write_string(cfg, "ffaudio", "proxy_host",
				      "127.0.0.1");
		xmms_cfg_write_int(cfg, "ffaudio", "proxy_port",
				   (int) config->proxy_port);
		xmms_cfg_write_boolean(cfg, "ffaudio", "proxy_use_auth", TRUE);
		xmms_cfg_write_string(cfg, "ffaudio", "proxy_user", "user");
		xmms_cfg_write_string(cfg, "ffaudio", "proxy_pass", "pass");
	}
	g_assert_true(xmms_cfg_write_file(cfg, path));
	xmms_cfg_free(cfg);
	g_free(path);
}

static void clear_config(void)
{
	gchar *path = config_path();

	g_unlink(path);
	g_free(path);
}

static gint count_threads_named(const char *name)
{
	GDir *dir = g_dir_open("/proc/self/task", 0, NULL);

	if (!dir)
		return -1;
	gint count = 0;
	const gchar *entry;

	while ((entry = g_dir_read_name(dir)))
	{
		g_autofree gchar *path = g_strdup_printf(
			"/proc/self/task/%s/comm", entry);
		g_autofree gchar *contents = NULL;

		if (g_file_get_contents(path, &contents, NULL, NULL))
		{
			g_strstrip(contents);
			if (g_strcmp0(contents, name) == 0)
				count++;
		}
	}
	g_dir_close(dir);
	return count;
}

static void wait_no_ffaudio_threads(guint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;
	gint count;

	do
	{
		count = count_threads_named("ffaudio");
		if (count == 0)
			return;
		if (g_get_monotonic_time() >= deadline)
			g_error("ffaudio worker threads remain: %d", count);
		g_usleep(5000);
	} while (count > 0);
}

static void wait_playback_end(InputPlugin *plugin, InputCapture *audio,
			      guint timeout_ms)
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

static void pump_until_writes(InputPlugin *plugin, InputCapture *audio,
			      int writes, guint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;

	while (g_atomic_int_get(&audio->writes) < writes)
	{
		int time = plugin->get_time();

		if (time < 0)
			g_error("playback ended early at %d ms", time);
		if (g_get_monotonic_time() >= deadline)
			g_error("timed out waiting for output writes");
		g_usleep(1000);
	}
}

static void test_plugin_http_playback(void)
{
	clear_config();
	GByteArray *wav = ffaudio_network_wav(48000, 1);
	FfHttpServerOptions server_options = {
		.body = wav->data,
		.body_len = wav->len,
		.delay_ms = 300,
	};
	FfHttpServer *server = ff_http_server_start(&server_options, NULL);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/delay",
				     ff_http_server_port(server));
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	gchar *title = NULL;
	int length = 0;

	gint64 claim_start = g_get_monotonic_time();
	g_assert_true(plugin->is_our_file(url));
	plugin->get_song_info(url, &title, &length);
	gint64 claim_elapsed = g_get_monotonic_time() - claim_start;
	g_assert_cmpint(claim_elapsed, <, 250 * G_TIME_SPAN_MILLISECOND);
	g_assert_nonnull(title);
	g_assert_nonnull(strstr(title, "delay"));
	g_assert_cmpint(length, ==, -1);
	g_assert_cmpuint(ff_http_server_requests(server), ==, 0);
	g_assert_cmpuint(ff_http_server_connections(server), ==, 0);
	g_free(title);
	gint64 start = g_get_monotonic_time();

	plugin->play_file(url);
	gint64 play_ms = (g_get_monotonic_time() - start) / 1000;

	g_assert_cmpint(play_ms, <, 250);
	wait_playback_end(plugin, &audio, 5000);
	plugin->stop();
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_true(audio.opened_on_caller);
	g_assert_true(audio.informed_on_caller);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.rate, ==, 48000);
	g_assert_cmpint(audio.channels, ==, 1);
	g_assert_cmpuint(audio.pcm->len, >=, 48000 * 2);
	g_assert_nonnull(audio.title);
	g_assert_nonnull(strstr(audio.title, "delay"));
	input_harness_close();
	wait_no_ffaudio_threads(1000);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(wav);
}


static void test_plugin_proxy_config(void)
{
	clear_config();
	GByteArray *wav = ffaudio_network_wav(24000, 1);
	FfHttpServerOptions server_options = {
		.body = wav->data,
		.body_len = wav->len,
		.mode = FF_HTTP_PROXY,
		.proxy_auth = TRUE,
		.proxy_user = "user",
		.proxy_pass = "pass",
	};
	FfHttpServer *server = ff_http_server_start(&server_options, NULL);
	TestConfig config = {
		.use_proxy = TRUE,
		.proxy_port = ff_http_server_port(server),
		.buffer_kb = 4,
		.prebuffer = 10,
	};

	write_config(&config);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	const char *url = "http://radio.example/audio.wav";

	g_assert_true(plugin->is_our_file((char *) url));
	g_assert_cmpuint(ff_http_server_requests(server), ==, 0);
	plugin->play_file((char *) url);
	wait_playback_end(plugin, &audio, 5000);
	plugin->stop();
	gchar *last = ff_http_server_last_request(server);

	g_assert_nonnull(last);
	g_assert_nonnull(strstr(last,
		"GET http://radio.example/audio.wav HTTP/1.1"));
	g_assert_nonnull(strstr(last,
		"Proxy-Authorization: Basic dXNlcjpwYXNz"));
	g_free(last);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpuint(audio.pcm->len, >=, 24000 * 2);
	input_harness_close();
	clear_config();
	ff_http_server_stop(server);
	g_byte_array_unref(wav);
}

static void test_plugin_startup_stop(void)
{
	clear_config();
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions server_options = {
		.body = wav->data,
		.body_len = wav->len,
	};
	FfHttpServer *server = ff_http_server_start(&server_options, NULL);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/stall-headers",
				     ff_http_server_port(server));
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	gint64 start = g_get_monotonic_time();

	plugin->play_file(url);
	gint64 play_ms = (g_get_monotonic_time() - start) / 1000;

	g_assert_cmpint(play_ms, <, 250);
	g_assert_true(ff_http_server_wait_requests(server, 1, 1000));
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->pause(TRUE);
	start = g_get_monotonic_time();
	plugin->stop();
	gint64 stop_ms = (g_get_monotonic_time() - start) / 1000;

	g_test_message("network stop %ld ms", (long) stop_ms);
	g_assert_cmpint(stop_ms, <, 1000);
	g_assert_cmpint(audio.opens, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	wait_no_ffaudio_threads(1000);
	input_harness_close();
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(wav);
}

static void test_plugin_unload_cleanup(void)
{
	clear_config();
	GByteArray *wav = ffaudio_network_wav(4800, 1);
	FfHttpServerOptions server_options = {
		.body = wav->data,
		.body_len = wav->len,
	};
	FfHttpServer *server = ff_http_server_start(&server_options, NULL);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/stall-headers",
				     ff_http_server_port(server));
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->play_file(url);
	g_assert_true(ff_http_server_wait_requests(server, 1, 1000));
	gint64 start = g_get_monotonic_time();

	input_harness_close();
	gint64 cleanup_ms = (g_get_monotonic_time() - start) / 1000;

	g_test_message("network unload %ld ms", (long) cleanup_ms);
	g_assert_cmpint(cleanup_ms, <, 1000);
	wait_no_ffaudio_threads(1000);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(wav);
}

static void test_plugin_pause_stalled_read_stop(void)
{
	clear_config();
	TestConfig config = {
		.buffer_kb = 4,
		.prebuffer = 10,
	};

	write_config(&config);
	GByteArray *wav = ffaudio_network_wav(3 * 48000, 1);
	FfHttpServerOptions server_options = {
		.body = wav->data,
		.body_len = wav->len,
		.stall_after = 200 * 1024,
	};
	FfHttpServer *server = ff_http_server_start(&server_options, NULL);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/stall-body",
				     ff_http_server_port(server));
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->play_file(url);
	pump_until_writes(plugin, &audio, 1, 3000);
	g_assert_cmpuint(audio.pcm->len, >, 0);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	g_usleep(50 * 1000);
	gint64 start = g_get_monotonic_time();
	plugin->stop();
	gint64 stop_ms = (g_get_monotonic_time() - start) / 1000;

	g_test_message("network stop %ld ms", (long) stop_ms);
	g_assert_cmpint(stop_ms, <, 1000);
	g_assert_cmpint(audio.closes, ==, 1);
	wait_no_ffaudio_threads(1000);
	input_harness_close();
	clear_config();
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(wav);
}

static void write_ca_and_run(const char *url, gboolean valid_ca,
			     gboolean expect_success)
{
	GError *error = NULL;
	gchar *ca = valid_ca ? ff_test_write_tls_file(ff_test_ca_pem(), &error) :
		NULL;

	if (valid_ca)
		g_assert_no_error(error);
	gchar *saved = g_strdup(g_getenv("SSL_CERT_FILE"));

	if (valid_ca)
		g_setenv("SSL_CERT_FILE", ca, TRUE);
	else
		g_unsetenv("SSL_CERT_FILE");
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->play_file((char *) url);
	if (expect_success)
	{
		wait_playback_end(plugin, &audio, 5000);
		plugin->stop();
		g_assert_cmpint(audio.opens, ==, 1);
		g_assert_cmpuint(audio.pcm->len, >, 0);
	}
	else
	{
		gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
		int time;

		while ((time = plugin->get_time()) >= 0)
		{
			if (g_get_monotonic_time() >= deadline)
				g_error("failed HTTPS playback did not end");
			g_usleep(1000);
		}
		g_assert_cmpint(time, ==, -1);
		plugin->stop();
		g_assert_cmpint(audio.opens, ==, 0);
		g_assert_cmpuint(audio.pcm->len, ==, 0);
	}
	input_harness_close();
	wait_no_ffaudio_threads(1000);
	if (saved)
		g_setenv("SSL_CERT_FILE", saved, TRUE);
	else
		g_unsetenv("SSL_CERT_FILE");
	g_clear_pointer(&saved, g_free);
	if (ca)
	{
		g_unlink(ca);
		g_free(ca);
	}
}

static void test_plugin_https_valid(void)
{
	clear_config();
	GByteArray *wav = ffaudio_network_wav(24000, 1);
	FfHttpServerOptions options = {
		.body = wav->data,
		.body_len = wav->len,
		.tls = TRUE,
	};
	FfHttpServer *server = ff_http_server_start(&options, NULL);
	gchar *url = g_strdup_printf("https://localhost:%u/audio",
				     ff_http_server_port(server));

	write_ca_and_run(url, TRUE, TRUE);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(wav);
}

static void test_plugin_https_bad_cert(void)
{
	clear_config();
	GByteArray *wav = ffaudio_network_wav(24000, 1);
	FfHttpServerOptions options = {
		.body = wav->data,
		.body_len = wav->len,
		.tls = TRUE,
	};
	FfHttpServer *server = ff_http_server_start(&options, NULL);
	gchar *url = g_strdup_printf("https://localhost:%u/audio",
				     ff_http_server_port(server));

	write_ca_and_run(url, FALSE, FALSE);
	g_assert_cmpuint(ff_http_server_connections(server), >=, 1);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(wav);
}

static void test_plugin_https_bad_hostname(void)
{
	clear_config();
	GByteArray *wav = ffaudio_network_wav(24000, 1);
	FfHttpServerOptions options = {
		.body = wav->data,
		.body_len = wav->len,
		.tls = TRUE,
	};
	FfHttpServer *server = ff_http_server_start(&options, NULL);
	gchar *url = g_strdup_printf("https://127.0.0.1:%u/audio",
				     ff_http_server_port(server));

	write_ca_and_run(url, TRUE, FALSE);
	g_assert_cmpuint(ff_http_server_connections(server), >=, 1);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(wav);
}

void ffaudio_register_network_plugin_tests(void)
{
	g_test_add_func("/ffaudio/network/plugin/http-playback",
			test_plugin_http_playback);
	g_test_add_func("/ffaudio/network/plugin/proxy-config",
			test_plugin_proxy_config);
	g_test_add_func("/ffaudio/network/plugin/startup-stop",
			test_plugin_startup_stop);
	g_test_add_func("/ffaudio/network/plugin/unload-cleanup",
			test_plugin_unload_cleanup);
	g_test_add_func("/ffaudio/network/plugin/pause-stalled-read-stop",
			test_plugin_pause_stalled_read_stop);
	g_test_add_func("/ffaudio/network/plugin/https-valid",
			test_plugin_https_valid);
	g_test_add_func("/ffaudio/network/plugin/https-bad-cert",
			test_plugin_https_bad_cert);
	g_test_add_func("/ffaudio/network/plugin/https-bad-hostname",
			test_plugin_https_bad_hostname);
}
