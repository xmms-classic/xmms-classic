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

void ffaudio_register_network_save_plugin_test(void)
{
	g_test_add_func("/ffaudio/network/plugin/save-stream",
			test_plugin_save_stream);
}
