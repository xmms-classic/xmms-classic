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
		dir = g_dir_make_tmp("xmms-ffaudio-radio.XXXXXX", NULL);
		g_assert_nonnull(dir);
		g_setenv("XMMS_USER_DIR", dir, TRUE);
	}
	return dir;
}

static void write_radio_config_with_title(gboolean title_streaming)
{
	g_autofree gchar *path = g_build_filename(config_dir(), "config",
						  NULL);
	ConfigFile *cfg = xmms_cfg_new();

	xmms_cfg_write_int(cfg, "ffaudio", "http_buffer_size", 4);
	xmms_cfg_write_int(cfg, "ffaudio", "http_prebuffer", 10);
	xmms_cfg_write_boolean(cfg, "ffaudio", "cast_title_streaming",
			       title_streaming);
	g_assert_true(xmms_cfg_write_file(cfg, path));
	xmms_cfg_free(cfg);
}

static void write_radio_config(void)
{
	write_radio_config_with_title(TRUE);
}

static GByteArray *icy_block(const char *title)
{
	gsize text_len = 0;
	gchar *text = NULL;

	if (title)
	{
		text = g_strdup_printf("StreamTitle='%s';", title);
		text_len = strlen(text);
	}
	gsize padded = ((text_len + 15) / 16) * 16;

	g_assert_cmpuint(padded / 16, <=, 255);
	GByteArray *block = g_byte_array_new();
	guint8 length = (guint8)(padded / 16);

	g_byte_array_append(block, &length, 1);
	if (padded > 0)
	{
		guint8 *zero = g_malloc0(padded);

		memcpy(zero, text, text_len);
		g_byte_array_append(block, zero, padded);
		g_free(zero);
	}
	g_free(text);
	return block;
}

static GByteArray *icy_channel(const guint8 *audio, gsize len, guint metaint,
			       const char *const *titles, guint title_count)
{
	GByteArray *out = g_byte_array_new();
	gsize pos = 0;
	guint used = 0;

	while (pos < len)
	{
		gsize chunk = MIN((gsize) metaint, len - pos);

		g_byte_array_append(out, audio + pos, chunk);
		pos += chunk;
		if (pos >= len)
			break;
		GByteArray *block = icy_block(used < title_count ?
					      titles[used++] : NULL);

		g_byte_array_append(out, block->data, block->len);
		g_byte_array_unref(block);
	}
	return out;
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

static void test_plugin_radio_icy_playback(void)
{
	GByteArray *wav = ffaudio_network_mp3(96000);
	const char *titles[] = { "Station A", "Station B" };
	GByteArray *body = icy_channel(wav->data, wav->len, 4096,
				       titles, G_N_ELEMENTS(titles));
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
		.icy_metaint = 4096,
		.icy_name = "Radio",
	};
	FfHttpServer *server = ff_http_server_start(&options, NULL);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/ok",
				     ff_http_server_port(server));
	write_radio_config();
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	gchar *title = NULL;
	int length = 0;

	g_assert_true(plugin->is_our_file(url));
	plugin->get_song_info(url, &title, &length);
	g_assert_nonnull(title);
	g_assert_nonnull(strstr(title, "ok"));
	g_assert_cmpint(length, ==, -1);
	g_assert_cmpuint(ff_http_server_requests(server), ==, 0);
	g_free(title);
	plugin->play_file(url);
	wait_playback_end(plugin, 5000);
	plugin->stop();
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.length, ==, -1);
	g_assert_cmpuint(audio.pcm->len, >=, 48000 * 2);
	g_assert_cmpstr(audio.title, ==, "Station B");
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	input_harness_close();
	wait_no_ffaudio_threads(1000);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(body);
	g_byte_array_unref(wav);

	GByteArray *change_mp3 = ffaudio_network_mp3_format_change();
	GByteArray *change_body = icy_channel(change_mp3->data, change_mp3->len,
					      4096, NULL, 0);
	FfHttpServerOptions change_options = {
		.body = change_body->data,
		.body_len = change_body->len,
		.icy_metaint = 4096,
		.icy_name = "Format Radio",
	};
	FfHttpServer *change_server = ff_http_server_start(&change_options,
							   NULL);
	gchar *change_url = g_strdup_printf("http://127.0.0.1:%u/ok",
					     ff_http_server_port(change_server));
	InputCapture change_audio;

	write_radio_config_with_title(FALSE);
	InputPlugin *change_plugin = input_harness_open(FFAUDIO_MODULE,
							&change_audio);
	change_plugin->play_file(change_url);
	wait_playback_end(change_plugin, 5000);
	change_plugin->stop();
	gchar *change_last = ff_http_server_last_request(change_server);

	g_assert_nonnull(change_last);
	g_assert_null(strstr(change_last, "Icy-MetaData"));
	g_free(change_last);
	g_assert_cmpint(change_audio.opens, >=, 2);
	g_assert_cmpint(change_audio.closes, ==, change_audio.opens);
	g_assert_cmpint(change_audio.rate, ==, 48000);
	g_assert_cmpint(change_audio.channels, ==, 2);
	g_assert_cmpuint(change_audio.pcm->len, >, 900000);
	g_assert_true(ff_http_server_wait_idle(change_server, 1000));
	input_harness_close();
	wait_no_ffaudio_threads(1000);
	ff_http_server_stop(change_server);
	g_free(change_url);
	g_byte_array_unref(change_body);
	g_byte_array_unref(change_mp3);
}

static void test_plugin_radio_pause_seek_shutdown(void)
{
	GByteArray *wav = ffaudio_network_mp3(6 * 48000);
	const char *titles[] = { "Paused Song" };
	GByteArray *body = icy_channel(wav->data, wav->len, 4096,
				       titles, 1);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
		.icy_metaint = 4096,
		.stall_after = 40 * 1024,
	};
	FfHttpServer *server = ff_http_server_start(&options, NULL);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u/stall-body",
				     ff_http_server_port(server));
	write_radio_config();
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->play_file(url);
	pump_until_writes(plugin, &audio, 1, 3000);
	g_assert_cmpint(audio.length, ==, -1);
	guint requests = ff_http_server_requests(server);

	plugin->seek(2);
	g_assert_cmpint(plugin->get_time(), !=, 2000);
	g_usleep(50 * 1000);
	g_assert_cmpuint(ff_http_server_requests(server), ==, requests);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	guint pcm_before = audio.pcm->len;

	g_usleep(50 * 1000);
	g_assert_cmpuint(audio.pcm->len, ==, pcm_before);
	plugin->pause(FALSE);
	g_assert_false(audio.paused);
	plugin->stop();
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	input_harness_close();
	wait_no_ffaudio_threads(1000);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(body);
	g_byte_array_unref(wav);
}

static void test_plugin_radio_file_switch(void)
{
	GByteArray *old_wav = ffaudio_network_mp3(6 * 48000);
	const char *old_titles[] = { "Old Station" };
	GByteArray *old_body = icy_channel(old_wav->data, old_wav->len, 4096,
					   old_titles, 1);
	FfHttpServerOptions old_options = {
		.body = old_body->data,
		.body_len = old_body->len,
		.icy_metaint = 4096,
		.stall_after = 40 * 1024,
	};
	FfHttpServer *old_server = ff_http_server_start(&old_options, NULL);
	gchar *old_url = g_strdup_printf("http://127.0.0.1:%u/stall-body",
					 ff_http_server_port(old_server));
	GByteArray *new_wav = ffaudio_network_mp3(48000);
	const char *new_titles[] = { "New Station" };
	GByteArray *new_body = icy_channel(new_wav->data, new_wav->len, 4096,
					   new_titles, 1);
	FfHttpServerOptions new_options = {
		.body = new_body->data,
		.body_len = new_body->len,
		.icy_metaint = 4096,
	};
	FfHttpServer *new_server = ff_http_server_start(&new_options, NULL);
	gchar *new_url = g_strdup_printf("http://127.0.0.1:%u/ok",
					 ff_http_server_port(new_server));
	write_radio_config();
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->play_file(old_url);
	g_assert_true(ff_http_server_wait_requests(old_server, 1, 1000));
	g_usleep(20 * 1000);
	plugin->play_file(new_url);
	wait_playback_end(plugin, 5000);
	plugin->stop();
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.length, ==, -1);
	g_assert_cmpstr(audio.title, ==, "New Station");
	g_assert_cmpuint(audio.pcm->len, >=, 24000 * 2);
	g_assert_true(ff_http_server_wait_idle(old_server, 1000));
	g_assert_true(ff_http_server_wait_idle(new_server, 1000));
	input_harness_close();
	wait_no_ffaudio_threads(1000);
	ff_http_server_stop(old_server);
	ff_http_server_stop(new_server);
	g_free(old_url);
	g_free(new_url);
	g_byte_array_unref(old_body);
	g_byte_array_unref(old_wav);
	g_byte_array_unref(new_body);
	g_byte_array_unref(new_wav);
}

static void test_plugin_radio_https(void)
{
	GError *error = NULL;
	gchar *ca = ff_test_write_tls_file(ff_test_ca_pem(), &error);

	g_assert_no_error(error);
	g_clear_error(&error);
	g_assert_nonnull(ca);
	g_autofree gchar *saved = g_strdup(g_getenv("SSL_CERT_FILE"));

	g_setenv("SSL_CERT_FILE", ca, TRUE);
	GByteArray *wav = ffaudio_network_mp3(48000);
	const char *titles[] = { "HTTPS Song" };
	GByteArray *body = icy_channel(wav->data, wav->len, 4096,
				       titles, 1);
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
		.tls = TRUE,
		.icy_metaint = 4096,
		.icy_name = "Secure Radio",
	};
	FfHttpServer *server = ff_http_server_start(&options, NULL);
	gchar *url = g_strdup_printf("https://localhost:%u/ok",
				     ff_http_server_port(server));
	write_radio_config();
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->play_file(url);
	wait_playback_end(plugin, 5000);
	plugin->stop();
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.length, ==, -1);
	g_assert_cmpstr(audio.title, ==, "HTTPS Song");
	g_assert_cmpuint(audio.pcm->len, >=, 24000 * 2);
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	input_harness_close();
	wait_no_ffaudio_threads(1000);
	if (saved)
		g_setenv("SSL_CERT_FILE", saved, TRUE);
	else
		g_unsetenv("SSL_CERT_FILE");
	g_unlink(ca);
	g_free(ca);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(body);
	g_byte_array_unref(wav);
}

static void check_radio_open_error(const char *path)
{
	GByteArray *body = g_byte_array_new();
	FfHttpServerOptions options = {
		.body = body->data,
		.body_len = body->len,
	};
	FfHttpServer *server = ff_http_server_start(&options, NULL);
	gchar *url = g_strdup_printf("http://127.0.0.1:%u%s",
				     ff_http_server_port(server), path);
	write_radio_config();
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->play_file(url);
	wait_playback_end(plugin, 5000);
	plugin->stop();
	g_assert_cmpint(audio.opens, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	g_assert_cmpuint(ff_http_server_requests(server), >=, 1);
	g_assert_cmpuint(ff_http_server_requests(server), <=, 2);
	g_assert_true(ff_http_server_wait_idle(server, 1000));
	input_harness_close();
	wait_no_ffaudio_threads(1000);
	ff_http_server_stop(server);
	g_free(url);
	g_byte_array_unref(body);
}

static void test_plugin_radio_error_reporting(void)
{
	check_radio_open_error("/not-found");
	check_radio_open_error("/icy-invalid");
}

static void test_plugin_radio_reopen_failure(void)
{
	GByteArray *mp3 = ffaudio_network_mp3_format_change();
	g_autofree gchar *dir = g_dir_make_tmp("xmms-ffaudio-reopen.XXXXXX",
						 NULL);
	g_assert_nonnull(dir);
	g_autofree gchar *path = g_build_filename(dir, "change.mp3", NULL);
	gboolean written = g_file_set_contents(path, (const gchar *) mp3->data,
					      (gssize) mp3->len, NULL);

	g_assert_true(written);
	g_byte_array_unref(mp3);
	write_radio_config();
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	input_harness_set_capacity(&audio, 0);
	plugin->play_file(path);
	audio.fail_open = TRUE;
	input_harness_set_capacity(&audio, 65536);
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	int time;

	while ((time = plugin->get_time()) >= 0)
	{
		if (g_get_monotonic_time() >= deadline)
			g_error("reopen failure did not stop playback");
		g_usleep(1000);
	}
	g_assert_cmpint(time, ==, -2);
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 2);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpuint(audio.pcm->len, >, 0);
	input_harness_close();
	wait_no_ffaudio_threads(1000);
	g_unlink(path);
	g_rmdir(dir);
}

void ffaudio_register_network_radio_plugin_tests(void)
{
	g_test_add_func("/ffaudio/network/plugin/radio-icy-playback",
			test_plugin_radio_icy_playback);
	g_test_add_func("/ffaudio/network/plugin/radio-pause-seek-shutdown",
			test_plugin_radio_pause_seek_shutdown);
	g_test_add_func("/ffaudio/network/plugin/radio-file-switch",
			test_plugin_radio_file_switch);
	g_test_add_func("/ffaudio/network/plugin/radio-https",
			test_plugin_radio_https);
	g_test_add_func("/ffaudio/network/plugin/radio-error-reporting",
			test_plugin_radio_error_reporting);
	g_test_add_func("/ffaudio/network/plugin/radio-reopen-failure",
			test_plugin_radio_reopen_failure);
}
