/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "test-config-sync-input-support.h"

static void test_ffaudio_migration_merge(void)
{
	gchar *dir;
	gchar *path;
	gchar *before;
	gchar *after;
	gint ack[2];
	gint release[2];

	begin_input_test("input-ffaudio-migration", &dir, &path);
	begin_blocking_save(ack, release);
	ff_audio_config_migrate();
	finish_blocking_save(ack, release);
	assert_value(path, "ffaudio", "use_replaygain", "TRUE");
	assert_value(path, "ffaudio", "http_buffer_size", "256");
	assert_value(path, "ffaudio", "proxy_host", "old-host");
	assert_value(path, "ffaudio", "proxy_user", "old-user");
	assert_value(path, "ffaudio", "proxy_pass", "old-pass");
	assert_value(path, "ffaudio", "unknown_key", "keep");
	assert_value(path, "vorbis", "http_buffer_size", "256");
	assert_value(path, "MPG123", "http_buffer_size", "512");
	assert_core_edit_preserved(path);

	ConfigFile *disk = xmms_cfg_open_file((gchar *) path);

	g_assert_nonnull(disk);
	xmms_cfg_write_int(disk, "vorbis", "http_buffer_size", 1024);
	xmms_cfg_write_string(disk, "MPG123", "proxy_host", "changed-mpg");
	g_assert_true(xmms_cfg_write_file(disk, (gchar *) path));
	xmms_cfg_free(disk);
	before = read_text(path);
	ff_audio_config_migrate();
	after = read_text(path);
	g_assert_cmpstr(after, ==, before);
	assert_value(path, "ffaudio", "http_buffer_size", "256");
	g_free(before);
	g_free(after);
	end_input_test(dir, path);
}

static void test_ffaudio_save_merge_removal_reopen(void)
{
	gchar *dir;
	gchar *path;
	FfAudioConfig config;
	FfAudioConfig reopened;
	gint ack[2];
	gint release[2];

	begin_input_test("input-ffaudio-save", &dir, &path);
	ff_audio_config_migrate();
	g_assert_true(config_save_flush());
	begin_blocking_save(ack, release);
	ff_audio_config_init(&config);
	config.use_replaygain = TRUE;
	config.use_anticlip = TRUE;
	config.http_buffer_size = 512;
	config.http_prebuffer = 40;
	config.use_proxy = TRUE;
	g_free(config.proxy_host);
	config.proxy_host = g_strdup("saved-proxy");
	config.proxy_port = 443;
	g_free(config.save_http_path);
	config.save_http_path = g_strdup("/tmp/saved");
	g_free(config.tag_format);
	config.tag_format = g_strdup("%t");
	ff_audio_config_save(&config);
	ff_audio_config_clear(&config);
	finish_blocking_save(ack, release);
	ff_audio_config_migrate();
	g_assert_true(config_save_flush());
	assert_value(path, "ffaudio", "use_replaygain", "TRUE");
	assert_value(path, "ffaudio", "use_anticlip", "TRUE");
	assert_value(path, "ffaudio", "http_buffer_size", "512");
	assert_value(path, "ffaudio", "http_prebuffer", "40");
	assert_value(path, "ffaudio", "use_proxy", "TRUE");
	assert_value(path, "ffaudio", "proxy_host", "saved-proxy");
	assert_value(path, "ffaudio", "proxy_port", "443");
	assert_value(path, "ffaudio", "save_http_path", "/tmp/saved");
	assert_value(path, "ffaudio", "tag_format", "%t");
	assert_value(path, "ffaudio", "unknown_key", "keep");
	assert_missing(path, "ffaudio", "proxy_user");
	assert_missing(path, "ffaudio", "proxy_pass");
	assert_value(path, "vorbis", "http_buffer_size", "256");
	assert_core_edit_preserved(path);

	ff_audio_config_load(&reopened);
	g_assert_true(reopened.use_replaygain);
	g_assert_true(reopened.use_anticlip);
	g_assert_cmpint(reopened.http_buffer_size, ==, 512);
	g_assert_cmpstr(reopened.proxy_host, ==, "saved-proxy");
	g_assert_cmpint(reopened.proxy_port, ==, 443);
	g_assert_null(reopened.proxy_user);
	g_assert_null(reopened.proxy_pass);
	g_assert_cmpstr(reopened.tag_format, ==, "%t");
	ff_audio_config_clear(&reopened);
	end_input_test(dir, path);
}

static void test_ffaudio_migration_failure_retry(void)
{
	gchar *dir;
	gchar *path;
	gchar *original;
	gchar *contents;
	gchar *before;
	gchar *after;
	gchar *value = NULL;

	begin_input_test("input-ffaudio-retry", &dir, &path);
	original = read_text(path);
	hook_fail_rename = TRUE;
	xmms_cfg_lock_file();
	ff_audio_config_migrate();
	xmms_cfg_unlock_file();
	g_assert_false(config_save_flush());
	g_assert_cmpint(hook_rename_attempts, ==, 1);
	contents = read_text(path);
	g_assert_cmpstr(contents, ==, original);
	g_free(contents);
	assert_missing(path, "ffaudio", "use_replaygain");
	assert_value(path, "vorbis", "http_buffer_size", "256");
	assert_value(path, "unrelated", "keep", "1");
	g_assert_true(config_save_get_update("ffaudio", "use_replaygain",
					     &value));
	g_assert_cmpstr(value, ==, "TRUE");
	g_free(value);

	ff_audio_config_migrate();
	g_assert_true(config_save_flush());
	g_assert_cmpint(hook_rename_attempts, ==, 2);
	assert_value(path, "ffaudio", "use_replaygain", "TRUE");
	assert_value(path, "ffaudio", "http_buffer_size", "256");
	assert_value(path, "vorbis", "http_buffer_size", "256");
	assert_value(path, "unrelated", "keep", "1");
	before = read_text(path);
	ff_audio_config_migrate();
	after = read_text(path);
	g_assert_cmpstr(after, ==, before);
	g_free(before);
	g_free(after);
	end_input_test(dir, path);
}

static void test_mpg123_save_merge(void)
{
	gchar *dir;
	gchar *path;
	MPG123Config config = {
		.resolution = 8,
		.channels = 1,
		.downsample = 2,
		.http_buffer_size = 64,
		.http_prebuffer = 10,
		.use_proxy = TRUE,
		.proxy_host = "saved-mpg-host",
		.proxy_port = 8888,
		.proxy_use_auth = TRUE,
		.proxy_user = NULL,
		.proxy_pass = NULL,
		.save_http_stream = TRUE,
		.save_http_path = "/tmp/mpg",
		.cast_title_streaming = FALSE,
		.use_udp_channel = TRUE,
		.id3_format = "%t",
		.title_override = TRUE,
		.disable_id3v2 = TRUE,
		.detect_by = 2,
	};
	gint ack[2];
	gint release[2];

	begin_input_test("input-mpg123-save", &dir, &path);
	begin_blocking_save(ack, release);
	mpg123_config_save(&config);
	finish_blocking_save(ack, release);
	assert_value(path, "MPG123", "resolution", "8");
	assert_value(path, "MPG123", "channels", "1");
	assert_value(path, "MPG123", "downsample", "2");
	assert_value(path, "MPG123", "http_buffer_size", "64");
	assert_value(path, "MPG123", "proxy_host", "saved-mpg-host");
	assert_value(path, "MPG123", "proxy_port", "8888");
	assert_value(path, "MPG123", "save_http_path", "/tmp/mpg");
	assert_value(path, "MPG123", "id3_format", "%t");
	assert_value(path, "MPG123", "detect_by", "2");
	assert_value(path, "MPG123", "unknown_key", "keep");
	assert_missing(path, "MPG123", "proxy_user");
	assert_missing(path, "MPG123", "proxy_pass");
	assert_core_edit_preserved(path);
	end_input_test(dir, path);
}

static void test_vorbis_save_merge(void)
{
	gchar *dir;
	gchar *path;
	vorbis_config_t config = {
		.http_buffer_size = 512,
		.http_prebuffer = 45,
		.use_proxy = TRUE,
		.proxy_host = "saved-vorbis-host",
		.proxy_port = 3128,
		.proxy_use_auth = TRUE,
		.proxy_user = NULL,
		.proxy_pass = NULL,
		.save_http_stream = TRUE,
		.save_http_path = "/tmp/vorbis",
		.tag_override = TRUE,
		.tag_format = "%t",
		.use_anticlip = TRUE,
		.use_replaygain = TRUE,
		.replaygain_mode = REPLAYGAIN_MODE_ALBUM,
		.use_booster = TRUE,
	};
	gint ack[2];
	gint release[2];

	begin_input_test("input-vorbis-save", &dir, &path);
	begin_blocking_save(ack, release);
	vorbis_config_save(&config);
	finish_blocking_save(ack, release);
	assert_value(path, "vorbis", "http_buffer_size", "512");
	assert_value(path, "vorbis", "http_prebuffer", "45");
	assert_value(path, "vorbis", "proxy_host", "saved-vorbis-host");
	assert_value(path, "vorbis", "proxy_port", "3128");
	assert_value(path, "vorbis", "save_http_path", "/tmp/vorbis");
	assert_value(path, "vorbis", "tag_format", "%t");
	assert_value(path, "vorbis", "use_anticlip", "TRUE");
	assert_value(path, "vorbis", "use_replaygain", "TRUE");
	assert_value(path, "vorbis", "replaygain_mode", "1");
	assert_value(path, "vorbis", "use_booster", "TRUE");
	assert_value(path, "vorbis", "unknown_key", "keep");
	assert_missing(path, "vorbis", "proxy_user");
	assert_missing(path, "vorbis", "proxy_pass");
	assert_core_edit_preserved(path);
	end_input_test(dir, path);
}

static void test_cdaudio_save_merge(void)
{
	gchar *dir;
	gchar *path;
	struct driveinfo first = {
		.device = "/dev/first",
		.directory = "/mnt/first/",
		.mixer = CDDA_MIXER_DRIVE,
		.dae = CDDA_READ_DAE,
	};
	struct driveinfo second = {
		.device = "/dev/second",
		.directory = "/mnt/second/",
		.mixer = CDDA_MIXER_NONE,
		.dae = CDDA_READ_ANALOG,
	};
	CDDAConfig config = {
		.cddb_server = "saved-cddb",
		.cddb_protocol_level = 3,
		.use_cddb = TRUE,
		.cdin_server = "saved-cdin",
		.use_cdin = TRUE,
		.title_override = TRUE,
		.name_format = "%p - %t",
	};
	gint ack[2];
	gint release[2];

	config.drives = g_list_append(config.drives, &first);
	config.drives = g_list_append(config.drives, &second);
	begin_input_test("input-cdaudio-save", &dir, &path);
	begin_blocking_save(ack, release);
	cdda_config_save(&config);
	g_list_free(config.drives);
	finish_blocking_save(ack, release);
	assert_value(path, "CDDA", "device", "/dev/first");
	assert_value(path, "CDDA", "directory", "/mnt/first/");
	assert_value(path, "CDDA", "mixer", "1");
	assert_value(path, "CDDA", "readmode", "1");
	assert_value(path, "CDDA", "device1", "/dev/second");
	assert_value(path, "CDDA", "directory1", "/mnt/second/");
	assert_value(path, "CDDA", "mixer1", "0");
	assert_value(path, "CDDA", "readmode1", "0");
	assert_value(path, "CDDA", "num_drives", "2");
	assert_value(path, "CDDA", "cddb_server", "saved-cddb");
	assert_value(path, "CDDA", "cddb_protocol_level", "3");
	assert_value(path, "CDDA", "cdin_server", "saved-cdin");
	assert_value(path, "CDDA", "name_format", "%p - %t");
	assert_value(path, "CDDA", "unknown_key", "keep");
	assert_core_edit_preserved(path);
	end_input_test(dir, path);
}

static void test_mikmod_save_merge(void)
{
	gchar *dir;
	gchar *path;
	MIKMODConfig config = {
		.mixing_freq = SAMPLE_FREQ_11,
		.volumefadeout = 1,
		.surround = 1,
		.force8bit = 1,
		.hidden_patterns = 1,
		.force_mono = 1,
		.interpolation = 0,
		.filename_titles = 1,
		.def_pansep = 33,
	};
	gint ack[2];
	gint release[2];

	begin_input_test("input-mikmod-save", &dir, &path);
	begin_blocking_save(ack, release);
	mikmod_config_save(&config);
	finish_blocking_save(ack, release);
	assert_value(path, "MIKMOD", "mixing_freq", "2");
	assert_value(path, "MIKMOD", "volumefadeout", "1");
	assert_value(path, "MIKMOD", "surround", "1");
	assert_value(path, "MIKMOD", "force8bit", "1");
	assert_value(path, "MIKMOD", "hidden_patterns", "1");
	assert_value(path, "MIKMOD", "force_mono", "1");
	assert_value(path, "MIKMOD", "interpolation", "0");
	assert_value(path, "MIKMOD", "panning_separation", "33");
	assert_value(path, "MIKMOD", "unknown_key", "keep");
	assert_core_edit_preserved(path);
	end_input_test(dir, path);
}

void register_config_sync_input_plugin_tests(void);
void register_config_sync_input_plugin_tests(void)
{
	g_test_add_func("/config-sync/input-ffaudio-migration",
			test_ffaudio_migration_merge);
	g_test_add_func("/config-sync/input-ffaudio-save",
			test_ffaudio_save_merge_removal_reopen);
	g_test_add_func("/config-sync/input-ffaudio-retry",
			test_ffaudio_migration_failure_retry);
	g_test_add_func("/config-sync/input-mpg123-save",
			test_mpg123_save_merge);
	g_test_add_func("/config-sync/input-vorbis-save",
			test_vorbis_save_merge);
	g_test_add_func("/config-sync/input-cdaudio-save",
			test_cdaudio_save_merge);
	g_test_add_func("/config-sync/input-mikmod-save",
			test_mikmod_save_merge);
}
