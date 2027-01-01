#include <glib/gstdio.h>
#include <libxmms/configfile.h>
#include "audio-fixture.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "Input/ffaudio/config.h"

static void test_id3v2_key_on_old_marker(void);

static gchar *config_path(void)
{
	return g_build_filename(ffaudio_vorbis_config_dir(), "config", NULL);
}

static gboolean write_config(ConfigFile *cfg)
{
	g_autofree gchar *path = config_path();
	gboolean written = xmms_cfg_write_file(cfg, path);

	xmms_cfg_free(cfg);
	return written;
}

static ConfigFile *open_config(void)
{
	g_autofree gchar *path = config_path();
	ConfigFile *cfg = xmms_cfg_open_file(path);

	g_assert_nonnull(cfg);
	return cfg;
}

static void read_legacy(ConfigFile *cfg, const char *section, const char *key,
			const char *expected)
{
	gchar *value = NULL;

	g_assert_true(xmms_cfg_read_string(cfg, (gchar *) section,
					   (gchar *) key, &value));
	g_assert_cmpstr(value, ==, expected);
	g_free(value);
}

static void assert_defaults(const FfAudioConfig *cfg)
{
	g_assert_false(cfg->use_replaygain);
	g_assert_cmpint(cfg->replaygain_mode, ==, FFAUDIO_REPLAYGAIN_TRACK);
	g_assert_false(cfg->use_anticlip);
	g_assert_false(cfg->use_booster);
	g_assert_cmpint(cfg->http_buffer_size, ==, 128);
	g_assert_cmpint(cfg->http_prebuffer, ==, 25);
	g_assert_true(cfg->cast_title_streaming);
	g_assert_false(cfg->use_proxy);
	g_assert_cmpstr(cfg->proxy_host, ==, "localhost");
	g_assert_cmpint(cfg->proxy_port, ==, 8080);
	g_assert_false(cfg->proxy_use_auth);
	g_assert_null(cfg->proxy_user);
	g_assert_null(cfg->proxy_pass);
	g_assert_false(cfg->save_http_stream);
	const gchar *home = g_get_home_dir();

	g_assert_cmpstr(cfg->save_http_path, ==, home);
	g_assert_false(cfg->tag_override);
	g_assert_false(cfg->disable_id3v2);
	g_assert_cmpstr(cfg->tag_format, ==, "%p - %t");
}

static void test_defaults(void)
{
	g_autofree gchar *path = config_path();
	FfAudioConfig cfg;

	g_unlink(path);
	ff_audio_config_load(&cfg);
	assert_defaults(&cfg);
	gboolean exists = g_file_test(path, G_FILE_TEST_EXISTS);

	g_assert_false(exists);
	ff_audio_config_clear(&cfg);
}

static void seed_legacy_config(void)
{
	ConfigFile *cfg = xmms_cfg_new();

	xmms_cfg_write_boolean(cfg, "vorbis", "use_replaygain", TRUE);
	xmms_cfg_write_int(cfg, "vorbis", "replaygain_mode", 1);
	xmms_cfg_write_boolean(cfg, "vorbis", "use_anticlip", TRUE);
	xmms_cfg_write_boolean(cfg, "vorbis", "use_booster", TRUE);
	xmms_cfg_write_int(cfg, "vorbis", "http_buffer_size", 256);
	xmms_cfg_write_int(cfg, "vorbis", "http_prebuffer", 40);
	xmms_cfg_write_boolean(cfg, "vorbis", "use_proxy", TRUE);
	xmms_cfg_write_string(cfg, "vorbis", "proxy_host", "vorbis-proxy");
	xmms_cfg_write_int(cfg, "vorbis", "proxy_port", 3128);
	xmms_cfg_write_boolean(cfg, "vorbis", "proxy_use_auth", TRUE);
	xmms_cfg_write_boolean(cfg, "vorbis", "save_http_stream", TRUE);
	xmms_cfg_write_string(cfg, "vorbis", "save_http_path",
			      "/tmp/ffaudio-streams");
	xmms_cfg_write_boolean(cfg, "vorbis", "tag_override", TRUE);
	xmms_cfg_write_string(cfg, "vorbis", "tag_format", "%a / %t");

	xmms_cfg_write_int(cfg, "MPG123", "http_buffer_size", 512);
	xmms_cfg_write_int(cfg, "MPG123", "http_prebuffer", 60);
	xmms_cfg_write_boolean(cfg, "MPG123", "use_proxy", FALSE);
	xmms_cfg_write_string(cfg, "MPG123", "proxy_host", "mpg-proxy");
	xmms_cfg_write_int(cfg, "MPG123", "proxy_port", 9);
	xmms_cfg_write_boolean(cfg, "MPG123", "proxy_use_auth", FALSE);
	xmms_cfg_write_string(cfg, "MPG123", "proxy_user", "mpg-user");
	xmms_cfg_write_string(cfg, "MPG123", "proxy_pass", "mpg-pass");
	xmms_cfg_write_boolean(cfg, "MPG123", "save_http_stream", FALSE);
	xmms_cfg_write_string(cfg, "MPG123", "save_http_path", "/tmp/mpg");
	xmms_cfg_write_boolean(cfg, "MPG123", "title_override", FALSE);
	xmms_cfg_write_string(cfg, "MPG123", "id3_format", "%f");
	xmms_cfg_write_boolean(cfg, "MPG123", "disable_id3v2", TRUE);
	g_assert_true(write_config(cfg));
}

static void test_upgrade_and_repeated_migration(void)
{
	g_autofree gchar *path = config_path();
	FfAudioConfig config;
	g_autofree gchar *before = NULL;
	g_autofree gchar *after = NULL;

	seed_legacy_config();
	/* Runtime loads are read-only. Legacy sections stay untouched and
	 * unmerged until the plugin init path migrates them. */
	ff_audio_config_load(&config);
	assert_defaults(&config);
	ff_audio_config_clear(&config);
	ConfigFile *saved = open_config();
	gchar *value = NULL;

	g_assert_false(xmms_cfg_read_string(saved, "ffaudio",
					    "use_replaygain", &value));
	xmms_cfg_free(saved);

	ff_audio_config_migrate();
	ff_audio_config_load(&config);
	g_assert_true(config.use_replaygain);
	g_assert_cmpint(config.replaygain_mode, ==, FFAUDIO_REPLAYGAIN_ALBUM);
	g_assert_true(config.use_anticlip);
	g_assert_true(config.use_booster);
	g_assert_cmpint(config.http_buffer_size, ==, 256);
	g_assert_cmpint(config.http_prebuffer, ==, 40);
	g_assert_true(config.use_proxy);
	g_assert_cmpstr(config.proxy_host, ==, "vorbis-proxy");
	g_assert_cmpint(config.proxy_port, ==, 3128);
	g_assert_true(config.proxy_use_auth);
	g_assert_cmpstr(config.proxy_user, ==, "mpg-user");
	g_assert_cmpstr(config.proxy_pass, ==, "mpg-pass");
	g_assert_true(config.save_http_stream);
	g_assert_cmpstr(config.save_http_path, ==, "/tmp/ffaudio-streams");
	g_assert_true(config.tag_override);
	g_assert_true(config.disable_id3v2);
	g_assert_cmpstr(config.tag_format, ==, "%a / %t");
	ff_audio_config_clear(&config);

	saved = open_config();
	gboolean enabled = FALSE;

	g_assert_true(xmms_cfg_read_boolean(saved, "ffaudio",
					    "use_replaygain", &enabled));
	g_assert_true(enabled);
	xmms_cfg_read_string(saved, "ffaudio", "proxy_user", &value);
	g_assert_cmpstr(value, ==, "mpg-user");
	g_free(value);
	value = NULL;
	xmms_cfg_read_string(saved, "ffaudio", "tag_format", &value);
	g_assert_cmpstr(value, ==, "%a / %t");
	g_free(value);
	read_legacy(saved, "vorbis", "http_buffer_size", "256");
	read_legacy(saved, "vorbis", "tag_format", "%a / %t");
	read_legacy(saved, "MPG123", "http_buffer_size", "512");
	read_legacy(saved, "MPG123", "proxy_host", "mpg-proxy");
	read_legacy(saved, "MPG123", "title_override", "FALSE");
	read_legacy(saved, "MPG123", "id3_format", "%f");
	xmms_cfg_free(saved);

	/* User changes after migration must survive repeated loads. */
	saved = open_config();
	xmms_cfg_write_int(saved, "ffaudio", "http_buffer_size", 512);
	xmms_cfg_write_boolean(saved, "ffaudio", "use_replaygain", FALSE);
	xmms_cfg_write_string(saved, "ffaudio", "proxy_host", "new-proxy");
	xmms_cfg_remove_key(saved, "ffaudio", "proxy_user");
	xmms_cfg_remove_key(saved, "ffaudio", "proxy_pass");
	g_assert_true(xmms_cfg_write_file(saved, path));
	xmms_cfg_free(saved);
	gboolean read_ok = g_file_get_contents(path, &before, NULL, NULL);

	g_assert_true(read_ok);

	for (int i = 0; i < 2; i++)
	{
		ff_audio_config_load(&config);
		g_assert_cmpint(config.http_buffer_size, ==, 512);
		g_assert_false(config.use_replaygain);
		g_assert_cmpstr(config.proxy_host, ==, "new-proxy");
		ff_audio_config_clear(&config);
	}
	read_ok = g_file_get_contents(path, &after, NULL, NULL);
	g_assert_true(read_ok);
	g_assert_cmpstr(after, ==, before);

	/* Even a later legacy edit does not replace canonical ffaudio keys. */
	saved = open_config();
	xmms_cfg_write_int(saved, "vorbis", "http_buffer_size", 1024);
	xmms_cfg_write_boolean(saved, "vorbis", "use_replaygain", TRUE);
	g_assert_true(xmms_cfg_write_file(saved, path));
	xmms_cfg_free(saved);
	g_free(before);
	before = NULL;
	g_free(after);
	after = NULL;
	read_ok = g_file_get_contents(path, &before, NULL, NULL);
	g_assert_true(read_ok);
	ff_audio_config_migrate();
	ff_audio_config_load(&config);
	g_assert_cmpint(config.http_buffer_size, ==, 512);
	g_assert_false(config.use_replaygain);
	g_assert_null(config.proxy_user);
	g_assert_null(config.proxy_pass);
	ff_audio_config_clear(&config);
	read_ok = g_file_get_contents(path, &after, NULL, NULL);
	g_assert_true(read_ok);
	g_assert_cmpstr(after, ==, before);
	saved = open_config();
	value = NULL;
	g_assert_false(xmms_cfg_read_string(saved, "ffaudio", "proxy_user",
					    &value));
	g_assert_false(xmms_cfg_read_string(saved, "ffaudio", "proxy_pass",
					    &value));
	read_legacy(saved, "MPG123", "proxy_user", "mpg-user");
	read_legacy(saved, "vorbis", "proxy_host", "vorbis-proxy");
	xmms_cfg_free(saved);
	g_unlink(path);
	test_id3v2_key_on_old_marker();
}

static void test_mpg123_upgrade_and_save_preserves_legacy(void)
{
	g_autofree gchar *path = config_path();
	FfAudioConfig config;
	ConfigFile *cfg = xmms_cfg_new();

	g_unlink(path);
	xmms_cfg_write_int(cfg, "MPG123", "http_buffer_size", 64);
	xmms_cfg_write_int(cfg, "MPG123", "http_prebuffer", 10);
	xmms_cfg_write_boolean(cfg, "MPG123", "use_proxy", TRUE);
	xmms_cfg_write_string(cfg, "MPG123", "proxy_host", "mpg-proxy");
	xmms_cfg_write_int(cfg, "MPG123", "proxy_port", 8888);
	xmms_cfg_write_boolean(cfg, "MPG123", "proxy_use_auth", TRUE);
	xmms_cfg_write_boolean(cfg, "MPG123", "save_http_stream", TRUE);
	xmms_cfg_write_string(cfg, "MPG123", "save_http_path", "/tmp/mpg");
	xmms_cfg_write_boolean(cfg, "MPG123", "title_override", TRUE);
	xmms_cfg_write_string(cfg, "MPG123", "id3_format", "%n %t");
	xmms_cfg_write_boolean(cfg, "MPG123", "cast_title_streaming", FALSE);
	g_assert_true(write_config(cfg));

	ff_audio_config_migrate();
	ff_audio_config_load(&config);
	g_assert_cmpint(config.http_buffer_size, ==, 64);
	g_assert_cmpint(config.http_prebuffer, ==, 10);
	g_assert_false(config.cast_title_streaming);
	g_assert_true(config.use_proxy);
	g_assert_cmpstr(config.proxy_host, ==, "mpg-proxy");
	g_assert_cmpint(config.proxy_port, ==, 8888);
	g_assert_true(config.proxy_use_auth);
	g_assert_true(config.save_http_stream);
	g_assert_cmpstr(config.save_http_path, ==, "/tmp/mpg");
	g_assert_true(config.tag_override);
	g_assert_cmpstr(config.tag_format, ==, "%n %t");
	g_assert_false(config.use_replaygain);

	g_free(config.tag_format);
	config.tag_format = g_strdup("%t");
	g_free(config.proxy_host);
	config.proxy_host = g_strdup("saved-proxy");
	ff_audio_config_save(&config);
	ff_audio_config_clear(&config);

	ConfigFile *saved = open_config();

	read_legacy(saved, "MPG123", "http_buffer_size", "64");
	read_legacy(saved, "MPG123", "proxy_host", "mpg-proxy");
	read_legacy(saved, "MPG123", "title_override", "TRUE");
	read_legacy(saved, "MPG123", "id3_format", "%n %t");
	read_legacy(saved, "MPG123", "cast_title_streaming", "FALSE");
	read_legacy(saved, "ffaudio", "cast_title_streaming", "FALSE");
	read_legacy(saved, "ffaudio", "tag_format", "%t");
	read_legacy(saved, "ffaudio", "proxy_host", "saved-proxy");
	xmms_cfg_free(saved);

	ff_audio_config_load(&config);
	g_assert_cmpstr(config.tag_format, ==, "%t");
	g_assert_cmpstr(config.proxy_host, ==, "saved-proxy");
	g_assert_false(config.cast_title_streaming);
	ff_audio_config_clear(&config);
	g_unlink(path);
}

static void test_title_preferences(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-config-title");
	GError *error = NULL;
	g_autofree gchar *path = config_path();

	g_unlink(path);
	g_autofree gchar *clip = ffaudio_fixture_encode_clip(
		ctx, 48000, 1, "tone.wav", NULL, &error);
	g_assert_no_error(error);
	ConfigFile *cfg = xmms_cfg_new();

	xmms_cfg_write_boolean(cfg, FFAUDIO_CONFIG_SECTION, "tag_override",
			       TRUE);
	xmms_cfg_write_string(cfg, FFAUDIO_CONFIG_SECTION, "tag_format",
			      "%a / %t");
	g_assert_true(write_config(cfg));

	g_autofree gchar *title = NULL;
	int length = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->get_song_info(clip, &title, &length);
	g_assert_cmpstr(title, ==, "Weather / Rain");
	plugin->play_file(clip);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpstr(audio.title, ==, "Weather / Rain");
	g_assert_cmpint(audio.length, ==, length);
	input_harness_close();
	g_unlink(path);
}

static void test_id3v2_key_on_old_marker(void)
{
	g_autofree gchar *path = config_path();
	FfAudioConfig config;
	ConfigFile *cfg = xmms_cfg_new();

	g_unlink(path);
	xmms_cfg_write_boolean(cfg, FFAUDIO_CONFIG_SECTION,
			       "legacy_migrated", TRUE);
	xmms_cfg_write_boolean(cfg, FFAUDIO_CONFIG_SECTION,
			       "use_replaygain", TRUE);
	xmms_cfg_write_boolean(cfg, "MPG123", "disable_id3v2", TRUE);
	xmms_cfg_write_boolean(cfg, "MPG123", "cast_title_streaming",
			       FALSE);
	g_assert_true(write_config(cfg));
	ff_audio_config_migrate();
	ff_audio_config_load(&config);
	g_assert_true(config.disable_id3v2);
	g_assert_false(config.cast_title_streaming);
	g_assert_true(config.use_replaygain);
	ff_audio_config_clear(&config);
	ConfigFile *saved = open_config();
	gboolean value = FALSE;

	g_assert_true(xmms_cfg_read_boolean(
		saved, FFAUDIO_CONFIG_SECTION, "disable_id3v2", &value));
	g_assert_true(value);
	g_assert_true(xmms_cfg_read_boolean(
		saved, FFAUDIO_CONFIG_SECTION, "cast_title_streaming", &value));
	g_assert_false(value);
	xmms_cfg_free(saved);

	cfg = xmms_cfg_new();
	xmms_cfg_write_boolean(cfg, FFAUDIO_CONFIG_SECTION,
			       "legacy_migrated", TRUE);
	xmms_cfg_write_boolean(cfg, FFAUDIO_CONFIG_SECTION,
			       "disable_id3v2", FALSE);
	xmms_cfg_write_boolean(cfg, FFAUDIO_CONFIG_SECTION,
			       "cast_title_streaming", TRUE);
	g_assert_true(write_config(cfg));
	cfg = open_config();
	xmms_cfg_write_boolean(cfg, "MPG123", "disable_id3v2", TRUE);
	xmms_cfg_write_boolean(cfg, "MPG123", "cast_title_streaming",
			       FALSE);
	g_assert_true(xmms_cfg_write_file(cfg, path));
	xmms_cfg_free(cfg);
	ff_audio_config_migrate();
	ff_audio_config_load(&config);
	g_assert_false(config.disable_id3v2);
	g_assert_true(config.cast_title_streaming);
	ff_audio_config_clear(&config);
	g_unlink(path);
}

void ffaudio_register_config_tests(void)
{
	g_test_add_func("/ffaudio/config/defaults", test_defaults);
	g_test_add_func("/ffaudio/config/upgrade-repeated-migration",
			test_upgrade_and_repeated_migration);
	g_test_add_func("/ffaudio/config/mpg123-upgrade-rollback",
			test_mpg123_upgrade_and_save_preserves_legacy);
	g_test_add_func("/ffaudio/config/title-preferences",
			test_title_preferences);
}
