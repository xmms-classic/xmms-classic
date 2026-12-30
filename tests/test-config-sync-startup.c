/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "test-config-sync-support.h"
#include "xmms/util_scale.h"

static void apply_automatic_scale(gint baseline)
{
	cfg.skin_baseline_scale = CLAMP(baseline, 1, XMMS_SKIN_MAX_SCALE);
	cfg.doublesize = cfg.skin_baseline_scale - 1;
	if (cfg.skin_enlarge && cfg.doublesize + 1 < XMMS_SKIN_MAX_SCALE)
		cfg.doublesize++;
}

static gboolean config_bool(const gchar *path, const gchar *key)
{
	ConfigFile *file = xmms_cfg_open_file((gchar *) path);
	gboolean value = FALSE;

	g_assert_nonnull(file);
	g_assert_true(xmms_cfg_read_boolean(file, "xmms", (gchar *) key,
					    &value));
	xmms_cfg_free(file);
	return value;
}

static gfloat config_float(const gchar *path, const gchar *key)
{
	ConfigFile *file = xmms_cfg_open_file((gchar *) path);
	gfloat value = -1.0f;

	g_assert_nonnull(file);
	g_assert_true(xmms_cfg_read_float(file, "xmms", (gchar *) key,
					  &value));
	xmms_cfg_free(file);
	return value;
}

static void begin_startup_test(void)
{
	config_save_shutdown_cleanup();
	xmms_first_run = FALSE;
	save_failure_notices = 0;
	config_save_set_observer(NULL, NULL);
}

static void end_startup_test(gchar *dir, gchar *path)
{
	config_save_set_observer(NULL, NULL);
	config_save_shutdown_cleanup();
	g_free(path);
	teardown_profile(dir);
}

static void test_first_run_autoscale_layout_save(void)
{
	gchar *dir = setup_profile("first-run-autoscale");
	gchar *path = profile_path(dir, "config");

	begin_startup_test();
	config_save_set_observer(save_failure_observer, NULL);
	read_config();
	g_assert_true(xmms_first_run);
	g_assert_false(config_bool(path, "doublesize"));
	g_assert_true(config_bool(path, "skin_enlarge"));
	g_assert_true(config_save_key_loaded("xmms", "doublesize"));
	apply_automatic_scale(2);
	cfg.player_x = 123;
	cfg.player_y = 45;
	save_config();
	g_assert_true(config_save_flush());
	g_assert_cmpuint(save_failure_notices, ==, 0);
	g_assert_true(config_bool(path, "doublesize"));
	g_assert_true(config_bool(path, "skin_enlarge"));
	assert_config_int(path, "player_x", 123);
	assert_config_int(path, "player_y", 45);
	assert_config_int(path, "window_scale", 3);

	config_save_shutdown_cleanup();
	xmms_first_run = FALSE;
	read_config();
	g_assert_false(xmms_first_run);
	g_assert_true(cfg.skin_enlarge);
	g_assert_cmpint(cfg.player_x, ==, 123);
	g_assert_cmpint(cfg.player_y, ==, 45);
	apply_automatic_scale(2);
	g_assert_cmpint(cfg.doublesize, ==, 2);
	cfg.player_x = 200;
	save_config();
	g_assert_true(config_save_flush());
	assert_config_int(path, "player_x", 200);
	end_startup_test(dir, path);
}

static void test_first_run_normal_scale_manual_enlarge(void)
{
	gchar *dir = setup_profile("first-run-normal-scale");
	gchar *path = profile_path(dir, "config");

	begin_startup_test();
	config_save_set_observer(save_failure_observer, NULL);
	read_config();
	g_assert_true(xmms_first_run);
	apply_automatic_scale(1);
	cfg.player_x = 17;
	cfg.player_y = 29;
	save_config();
	g_assert_true(config_save_flush());
	g_assert_false(config_bool(path, "doublesize"));
	g_assert_true(config_bool(path, "skin_enlarge"));
	assert_config_int(path, "player_x", 17);
	assert_config_int(path, "player_y", 29);
	assert_config_int(path, "window_scale", 2);

	config_save_shutdown_cleanup();
	xmms_first_run = FALSE;
	read_config();
	apply_automatic_scale(1);
	g_assert_cmpint(cfg.doublesize, ==, 1);
	cfg.player_x = 64;
	cfg.player_y = 96;
	cfg.skin_enlarge = FALSE;
	cfg.doublesize = 0;
	save_config();
	g_assert_true(config_save_flush());
	g_assert_false(config_bool(path, "doublesize"));
	g_assert_false(config_bool(path, "skin_enlarge"));
	assert_config_int(path, "player_x", 64);
	assert_config_int(path, "player_y", 96);
	assert_config_int(path, "window_scale", 1);

	config_save_shutdown_cleanup();
	xmms_first_run = FALSE;
	read_config();
	apply_automatic_scale(1);
	g_assert_false(cfg.skin_enlarge);
	g_assert_cmpint(cfg.doublesize, ==, 0);
	g_assert_cmpint(cfg.player_x, ==, 64);
	g_assert_cmpint(cfg.player_y, ==, 96);
	end_startup_test(dir, path);
}

static void test_first_run_failed_write_not_baseline(void)
{
	gchar *dir = setup_profile("first-run-write-fail");
	gchar *path = profile_path(dir, "config");
	gchar *error;
	gboolean exists;

	begin_startup_test();
	g_assert_cmpint(g_chmod(dir, 0500), ==, 0);
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*write-config: unable to write initial configuration*");
	read_config();
	g_test_assert_expected_messages();
	g_assert_true(xmms_first_run);
	exists = g_file_test(path, G_FILE_TEST_EXISTS);
	g_assert_false(exists);
	g_assert_false(config_save_key_loaded("xmms", "doublesize"));
	config_save_set_observer(save_failure_observer, NULL);
	g_assert_cmpuint(save_failure_notices, ==, 1);
	g_assert_false(config_save_shutdown_ok());
	error = config_save_shutdown_error();
	g_assert_nonnull(error);
	g_assert_nonnull(strstr(error, "write-config"));
	g_free(error);
	config_save_set_observer(NULL, NULL);
	g_assert_cmpint(g_chmod(dir, 0700), ==, 0);
	apply_automatic_scale(2);
	save_config();
	g_assert_true(config_save_flush());
	g_assert_true(config_bool(path, "doublesize"));
	end_startup_test(dir, path);
}

static const gchar unreadable_sentinel[] =
	"[xmms]\n"
	"doublesize=FALSE\n"
	"snap_distance=42\n"
	"custom_key=keep\n"
	"[plugin]\n"
	"value=keep\n";

static void test_unreadable_config_preserved(void)
{
	gchar *dir;
	gchar *path;
	gchar *error;
	gchar *contents;
	gboolean is_dir;

	dir = setup_profile("unreadable-config");
	path = profile_path(dir, "config");
	g_assert_cmpint(g_mkdir(path, 0700), ==, 0);
	begin_startup_test();
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*read-config: unable to read existing configuration*");
	read_config();
	g_test_assert_expected_messages();
	g_assert_false(xmms_first_run);
	config_save_set_observer(save_failure_observer, NULL);
	g_assert_cmpuint(save_failure_notices, ==, 1);
	g_assert_false(config_save_shutdown_ok());
	error = config_save_shutdown_error();
	g_assert_nonnull(error);
	g_assert_nonnull(strstr(error, "read-config"));
	g_free(error);
	cfg.player_x = 77;
	save_config();
	g_assert_false(config_save_flush());
	is_dir = g_file_test(path, G_FILE_TEST_IS_DIR);
	g_assert_true(is_dir);
	g_assert_cmpint(g_rmdir(path), ==, 0);
	write_text(path, unreadable_sentinel);
	config_save_retry();
	g_assert_true(config_save_flush());
	contents = read_text(path);
	g_assert_nonnull(strstr(contents, "doublesize=FALSE"));
	g_assert_nonnull(strstr(contents, "snap_distance=42"));
	g_assert_nonnull(strstr(contents, "custom_key=keep"));
	g_assert_nonnull(strstr(contents, "[plugin]"));
	g_assert_nonnull(strstr(contents, "value=keep"));
	g_free(contents);
	assert_config_int(path, "player_x", 77);
	end_startup_test(dir, path);
}

static const gchar base_restart_config[] =
	"[xmms]\n"
	"equalizer_gain_format=db-v1\n"
	"equalizer_preamp=0\n"
	"skin_autoscale=%s\n"
	"skin_enlarge=%s\n"
	"skin_scale=%s\n"
	"doublesize=%s\n"
	"window_scale=%d\n"
	"player_x=10\n"
	"player_y=20\n"
	"[coverviewerxp]\n"
	"coverviewerxp_default_applied=TRUE\n";

static void write_restart_config(const gchar *path, const gchar *autoscale,
				 const gchar *enlarge, const gchar *scale,
				 const gchar *doublesize, gint window_scale)
{
	gchar *text = g_strdup_printf(base_restart_config, autoscale, enlarge,
				      scale, doublesize, window_scale);

	write_text(path, text);
	g_free(text);
}

static void test_explicit_scale_restart_save(void)
{
	gchar *dir = setup_profile("explicit-scale-restart");
	gchar *path = profile_path(dir, "config");

	write_restart_config(path, "TRUE", "TRUE", "1.0", "FALSE", 2);
	begin_startup_test();
	config_save_set_observer(save_failure_observer, NULL);
	read_config();
	g_assert_false(xmms_first_run);
	apply_automatic_scale(1);
	cfg.player_x = 88;
	save_config();
	g_assert_true(config_save_flush());
	g_assert_cmpuint(save_failure_notices, ==, 0);
	g_assert_false(config_bool(path, "doublesize"));
	g_assert_true(config_bool(path, "skin_enlarge"));
	g_assert_cmpfloat(config_float(path, "skin_scale"), ==, 1.0f);
	assert_config_int(path, "player_x", 88);
	assert_config_int(path, "window_scale", 2);
	end_startup_test(dir, path);
}

static void test_legacy_scale_restart_save(void)
{
	gchar *dir = setup_profile("legacy-scale-restart");
	gchar *path = profile_path(dir, "config");

	write_restart_config(path, "FALSE", "FALSE", "0", "TRUE", 2);
	begin_startup_test();
	config_save_set_observer(save_failure_observer, NULL);
	read_config();
	g_assert_false(xmms_first_run);
	apply_automatic_scale(2);
	g_assert_cmpint(cfg.doublesize, ==, 1);
	cfg.player_x = 55;
	save_config();
	g_assert_true(config_save_flush());
	g_assert_cmpuint(save_failure_notices, ==, 0);
	g_assert_true(config_bool(path, "doublesize"));
	g_assert_false(config_bool(path, "skin_autoscale"));
	g_assert_false(config_bool(path, "skin_enlarge"));
	g_assert_cmpfloat(config_float(path, "skin_scale"), ==, 0.0f);
	assert_config_int(path, "player_x", 55);
	assert_config_int(path, "window_scale", 2);
	end_startup_test(dir, path);
}

static void test_default_filename_process_lifetime(void)
{
	gchar *dir_a = setup_profile("default-filename-a");
	gchar *path_a = profile_path(dir_a, "config");
	gchar *dir_b = setup_profile("default-filename-b");
	gchar *path_b = profile_path(dir_b, "config");
	gchar *first = xmms_cfg_get_default_filename();
	gchar *second;
	gchar *third;

	g_assert_cmpstr(first, ==, path_b);
	g_setenv("XMMS_USER_DIR", dir_a, TRUE);
	second = xmms_cfg_get_default_filename();
	g_assert_cmpstr(second, ==, path_a);
	g_assert_true(xmms_cfg_get_default_filename() == second);
	g_assert_cmpstr(first, ==, path_b);
	g_setenv("XMMS_USER_DIR", dir_b, TRUE);
	third = xmms_cfg_get_default_filename();
	g_assert_cmpstr(third, ==, path_b);
	g_assert_cmpstr(first, ==, path_b);
	g_assert_cmpstr(second, ==, path_a);
	g_free(path_b);
	g_free(path_a);
	teardown_profile(dir_b);
	teardown_profile(dir_a);
}

void register_config_sync_startup_tests(void)
{
	g_test_add_func("/config-sync/default-filename-process-lifetime",
			test_default_filename_process_lifetime);
	g_test_add_func("/config-sync/first-run-autoscale-layout-save",
			test_first_run_autoscale_layout_save);
	g_test_add_func("/config-sync/first-run-normal-scale-manual-enlarge",
			test_first_run_normal_scale_manual_enlarge);
	g_test_add_func("/config-sync/first-run-failed-write-not-baseline",
			test_first_run_failed_write_not_baseline);
	g_test_add_func("/config-sync/unreadable-config-preserved",
			test_unreadable_config_preserved);
	g_test_add_func("/config-sync/explicit-scale-restart-save",
			test_explicit_scale_restart_save);
	g_test_add_func("/config-sync/legacy-scale-restart-save",
			test_legacy_scale_restart_save);
}
