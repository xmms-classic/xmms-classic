#include <glib.h>
#include <glib/gstdio.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "libxmms/configfile.h"
#include "libxmms/xmmsctrl.h"
#include "prefs_client.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif
#ifndef PRESET_PACING_OUTPUT
#define PRESET_PACING_OUTPUT "libfixture-pacing-output.so"
#endif

#define WAIT_ATTEMPTS 750
#define WAIT_DELAY_US 20000

static gchar *runtime_root;
static gchar *display_name;
static gchar *alsa_config;

static void append_le16(GByteArray *wav, guint16 value)
{
	guint8 bytes[2] = { value & 0xff, (value >> 8) & 0xff };

	g_byte_array_append(wav, bytes, sizeof bytes);
}

static void append_le32(GByteArray *wav, guint32 value)
{
	guint8 bytes[4] = {
		value & 0xff, (value >> 8) & 0xff,
		(value >> 16) & 0xff, (value >> 24) & 0xff
	};

	g_byte_array_append(wav, bytes, sizeof bytes);
}

static gchar *write_wav(const gchar *name)
{
	const guint data_bytes = 8000u * 8u;
	const guint total_bytes = 36u + data_bytes;
	g_autoptr(GByteArray) wav = g_byte_array_new();
	gchar *path = g_build_filename(runtime_root, name, NULL);
	guint8 *silence = g_malloc0(data_bytes);

	g_byte_array_append(wav, (const guint8 *) "RIFF", 4);
	append_le32(wav, total_bytes);
	g_byte_array_append(wav, (const guint8 *) "WAVEfmt ", 8);
	append_le32(wav, 16);
	append_le16(wav, 1);
	append_le16(wav, 1);
	append_le32(wav, 8000);
	append_le32(wav, 8000);
	append_le16(wav, 1);
	append_le16(wav, 8);
	g_byte_array_append(wav, (const guint8 *) "data", 4);
	append_le32(wav, data_bytes);
	g_byte_array_append(wav, silence, data_bytes);
	g_free(silence);
	{
		gboolean written = g_file_set_contents(
			path, (const gchar *) wav->data, wav->len, NULL);

		g_assert_true(written);
	}
	return path;
}

static void install_pacing_output(const gchar *home)
{
	gchar *directory = g_build_filename(home, ".xmms", "Plugins", "Output",
					    NULL);
	gchar *destination = g_build_filename(
		directory, "libfixture-pacing-output.so", NULL);
	gchar *contents = NULL;
	gsize length = 0;
	gboolean read_ok;
	gboolean written;

	g_mkdir_with_parents(directory, 0700);
	read_ok = g_file_get_contents(PRESET_PACING_OUTPUT, &contents,
				      &length, NULL);
	g_assert_true(read_ok);
	written = g_file_set_contents(destination, contents, length, NULL);
	g_assert_true(written);
	g_chmod(destination, 0700);
	g_free(contents);
	g_free(destination);
	g_free(directory);
}

static void write_preset(const gchar *path)
{
	ConfigFile *cfg = xmms_cfg_new();
	gint i;

	xmms_cfg_write_float(cfg, "Equalizer preset", "Preamp", -8.0f);
	for (i = 0; i < 10; i++)
	{
		gchar key[8];
		gfloat value = i == 0 ? 4.0f : (i == 1 ? -4.0f : 0.0f);

		g_snprintf(key, sizeof (key), "Band%d", i);
		xmms_cfg_write_float(cfg, "Equalizer preset", key, value);
	}
	{
		gboolean written = xmms_cfg_write_file(cfg, (gchar *) path);

		g_assert_true(written);
	}
	xmms_cfg_free(cfg);
}

static gchar *config_path_for(const gchar *home)
{
	return g_build_filename(home, ".xmms", "config", NULL);
}

static gchar *read_config_key(const gchar *home, const gchar *section,
			      const gchar *key)
{
	gchar *path = config_path_for(home);
	ConfigFile *cfg = xmms_cfg_open_file(path);
	gchar *value = NULL;

	if (cfg && xmms_cfg_read_string(cfg, (gchar *) section,
					(gchar *) key, &value))
	{
		if (cfg)
			xmms_cfg_free(cfg);
		g_free(path);
		return value;
	}
	if (cfg)
		xmms_cfg_free(cfg);
	g_free(path);
	return NULL;
}

static void write_config_key(const gchar *home, const gchar *section,
			     const gchar *key, const gchar *value)
{
	gchar *path = config_path_for(home);
	ConfigFile *cfg = xmms_cfg_open_file(path);
	gboolean written;

	if (!cfg)
		cfg = xmms_cfg_new();
	xmms_cfg_write_string(cfg, (gchar *) section, (gchar *) key,
			      (gchar *) value);
	written = xmms_cfg_write_file(cfg, path);
	xmms_cfg_free(cfg);
	g_free(path);
	g_assert_true(written);
}

static GPid spawn_player(const gchar *home)
{
	const gchar *argv[] = { XMMS_BINARY, NULL };
	gchar **environment = g_get_environ();
	GPid child = 0;

	environment = g_environ_setenv(environment, "HOME", home, TRUE);
	environment = g_environ_setenv(environment, "TMPDIR", runtime_root,
				       TRUE);
	environment = g_environ_setenv(environment, "DISPLAY", display_name,
				       TRUE);
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11",
				       TRUE);
	environment = g_environ_setenv(environment, "GSK_RENDERER", "cairo",
				       TRUE);
	environment = g_environ_setenv(environment, "GTK_USE_PORTAL", "0",
				       TRUE);
	environment = g_environ_setenv(environment, "ALSA_CONFIG_PATH",
				       alsa_config, TRUE);
	environment = g_environ_unsetenv(environment, "WAYLAND_DISPLAY");
	environment = g_environ_unsetenv(environment, "XMMS_USER_DIR");
	environment = g_environ_unsetenv(environment,
					 "XMMS_SOCKET_ABSTRACT");
	environment = g_environ_unsetenv(environment, "LD_PRELOAD");
	test_spawn_with_env(argv, environment, NULL, NULL, &child);
	g_strfreev(environment);
	return child;
}

static void wait_for_running(void)
{
	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		if (xmms_remote_is_running(0))
			return;
		g_usleep(WAIT_DELAY_US);
	}
	g_assertion_message(G_LOG_DOMAIN, __FILE__, __LINE__, G_STRFUNC,
			    "player did not start listening on its socket");
}

static void wait_clean_exit(GPid child)
{
	gint status = 0;
	gboolean exited = FALSE;

	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		if (waitpid(child, &status, WNOHANG) == child)
		{
			exited = TRUE;
			break;
		}
		g_usleep(WAIT_DELAY_US);
	}
	if (!exited)
		test_terminate_child(child);
	g_spawn_close_pid(child);
	g_assert_true(exited);
	{
		gboolean exited_normally = WIFEXITED(status);
		gint exit_status = WEXITSTATUS(status);

		g_assert_true(exited_normally);
		g_assert_cmpint(exit_status, ==, 0);
	}
}

static void wait_playlist_length(gint expected)
{
	gint length = -1;

	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		length = xmms_remote_get_playlist_length(0);
		if (length == expected)
			return;
		g_usleep(WAIT_DELAY_US);
	}
	g_assert_cmpint(length, ==, expected);
}

static void wait_playing(gboolean expected)
{
	gboolean playing = !expected;

	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		playing = xmms_remote_is_playing(0);
		if (playing == expected)
			return;
		g_usleep(WAIT_DELAY_US);
	}
	g_assert_cmpint(playing, ==, expected);
}

static void wait_eq_auto_loaded(gfloat expected)
{
	gfloat value = 0.0f;

	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		value = xmms_remote_get_eq_preamp(0);
		if (fabsf(value - expected) < 0.05f)
			return;
		g_usleep(WAIT_DELAY_US);
	}
	g_assert_cmpfloat(value, >, expected - 0.05f);
	g_assert_cmpfloat(value, <, expected + 0.05f);
}

static void wait_config_value(const gchar *home, const gchar *section,
			      const gchar *key, const gchar *expected)
{
	gchar *value = NULL;

	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		value = read_config_key(home, section, key);
		if (g_strcmp0(value, expected) == 0)
		{
			g_free(value);
			return;
		}
		g_free(value);
		value = NULL;
		g_usleep(WAIT_DELAY_US);
	}
	g_assert_cmpstr(value, ==, expected);
	g_free(value);
}

static PrefsClient *connect_prefs(void)
{
	PrefsClient *client = prefs_client_new(0);

	g_assert_true(prefs_client_register(client, "preferences"));
	return client;
}

static void assert_config_string(PrefsClient *client, const gchar *section,
				 const gchar *key, const gchar *expected)
{
	gchar *value = NULL;

	g_assert_true(prefs_client_config_get_string(client, section, key,
						     &value));
	g_assert_cmpstr(value, ==, expected);
	g_free(value);
}

static void play_and_check_preset(const gchar *home, const gchar *track)
{
	GPid child = spawn_player(home);
	PrefsClient *client;

	wait_for_running();
	client = connect_prefs();
	assert_config_string(client, "xmms", "eqpreset_default_file",
			     "custom_dir.eqx");
	assert_config_string(client, "xmms", "eqpreset_extension", "eqx");
	assert_config_string(client, "song_change", "cmd_line",
			     "notify-send kept");
	assert_config_string(client, "unrelated", "keep", "1");
	xmms_remote_playlist_clear(0);
	wait_playlist_length(0);
	xmms_remote_playlist_add_url_string(0, (gchar *) track);
	wait_playlist_length(1);
	xmms_remote_play(0);
	wait_playing(TRUE);
	wait_eq_auto_loaded(-8.0f);
	prefs_client_free(client);
	xmms_remote_quit(0);
	wait_clean_exit(child);
}

static void test_preset_settings_live_and_persist(void)
{
	gchar *home = g_build_filename(runtime_root, "profile", NULL);
	gchar *plugin;
	gchar *config;
	gchar *track;
	gchar *preset;
	gchar *value = NULL;
	PrefsClient *client;
	GPid child;

	g_mkdir_with_parents(home, 0700);
	install_pacing_output(home);
	plugin = g_build_filename(home, ".xmms", "Plugins", "Output",
				  "libfixture-pacing-output.so", NULL);
	config = g_strdup_printf(
		"[xmms]\nplayer_x=20\nplayer_y=20\n"
		"playlist_x=20\nplaylist_y=252\n"
		"playlist_visible=FALSE\nequalizer_visible=FALSE\n"
		"skin_autoscale=FALSE\nget_info_on_demand=FALSE\n"
		"equalizer_autoload=TRUE\nequalizer_active=TRUE\n"
		"output_plugin=%s\n[unrelated]\nkeep=1\n", plugin);
	test_write_config(home, config);
	g_free(config);
	g_free(plugin);

	track = write_wav("preset-live-track.wav");
	preset = g_build_filename(runtime_root, "custom_dir.eqx", NULL);
	write_preset(preset);

	child = spawn_player(home);
	wait_for_running();
	client = connect_prefs();
	assert_config_string(client, "xmms", "eqpreset_default_file",
			     "dir_default.preset");
	assert_config_string(client, "xmms", "eqpreset_extension", "preset");
	g_assert_false(prefs_client_config_get_string(client, "xmms",
						      "no_such_key", &value));
	g_assert_null(value);
	g_assert_true(prefs_client_config_set_string(client, "song_change",
						"cmd_line",
						"notify-send kept"));
	assert_config_string(client, "song_change", "cmd_line",
			     "notify-send kept");
	g_assert_true(prefs_client_config_set_string(client, "xmms",
					"eqpreset_default_file",
					"custom_dir.eqx"));
	g_assert_true(prefs_client_config_set_string(client, "xmms",
					"eqpreset_extension", "eqx"));
	wait_config_value(home, "xmms", "eqpreset_default_file",
			  "custom_dir.eqx");
	assert_config_string(client, "xmms", "eqpreset_default_file",
			     "custom_dir.eqx");
	assert_config_string(client, "xmms", "eqpreset_extension", "eqx");
	write_config_key(home, "xmms", "eqpreset_default_file",
			 "stale.preset");
	write_config_key(home, "xmms", "eqpreset_extension", "stale");
	assert_config_string(client, "xmms", "eqpreset_default_file",
			     "custom_dir.eqx");
	assert_config_string(client, "xmms", "eqpreset_extension", "eqx");

	xmms_remote_playlist_add_url_string(0, track);
	wait_playlist_length(1);
	xmms_remote_play(0);
	wait_playing(TRUE);
	wait_eq_auto_loaded(-8.0f);

	g_assert_true(prefs_client_config_set_string(client, "xmms",
						     "snap_distance", "42"));
	wait_config_value(home, "xmms", "snap_distance", "42");
	wait_config_value(home, "xmms", "eqpreset_default_file",
			  "custom_dir.eqx");
	wait_config_value(home, "xmms", "eqpreset_extension", "eqx");
	wait_config_value(home, "song_change", "cmd_line",
			  "notify-send kept");
	wait_config_value(home, "unrelated", "keep", "1");
	prefs_client_free(client);
	xmms_remote_quit(0);
	wait_clean_exit(child);

	value = read_config_key(home, "xmms", "eqpreset_default_file");
	g_assert_cmpstr(value, ==, "custom_dir.eqx");
	g_free(value);
	value = read_config_key(home, "xmms", "eqpreset_extension");
	g_assert_cmpstr(value, ==, "eqx");
	g_free(value);
	value = read_config_key(home, "song_change", "cmd_line");
	g_assert_cmpstr(value, ==, "notify-send kept");
	g_free(value);

	play_and_check_preset(home, track);

	g_remove(preset);
	g_free(preset);
	g_free(track);
	test_remove_tree(home);
	g_free(home);
}

int main(int argc, char **argv)
{
	const gchar *tmp = g_getenv("TMPDIR");
	g_autofree gchar *template = g_build_filename(
		tmp && *tmp ? tmp : "/tmp", "xmms-prefs-preset-live-XXXXXX",
		NULL);
	gint result;

	g_assert_nonnull(g_mkdtemp(template));
	runtime_root = g_strdup(template);
	g_setenv("HOME", runtime_root, TRUE);
	g_setenv("TMPDIR", runtime_root, TRUE);
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("XMMS_USER_DIR");
	alsa_config = g_build_filename(runtime_root, "alsa-null.conf", NULL);
	{
		gboolean written = g_file_set_contents(
			alsa_config,
			"pcm.!default {\n\ttype null\n}\n"
			"ctl.!default {\n\ttype null\n}\n", -1, NULL);

		g_assert_true(written);
	}
	g_test_init(&argc, &argv, NULL);
	display_name = g_strdup(g_getenv("DISPLAY"));
	g_assert_nonnull(display_name);
	g_test_add_func("/prefs-preset-live/settings-persist",
			test_preset_settings_live_and_persist);
	result = g_test_run();
	g_free(alsa_config);
	g_free(display_name);
	test_remove_tree(runtime_root);
	g_free(runtime_root);
	return result;
}
