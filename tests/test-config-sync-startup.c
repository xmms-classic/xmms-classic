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

static void test_first_run_autoscale_layout_save(void)
{
	gchar *dir = setup_profile("first-run-autoscale");
	gchar *path = profile_path(dir, "config");

	config_save_shutdown_cleanup();
	xmms_first_run = FALSE;
	clear_observer_conflicts();
	save_failure_notices = 0;
	config_save_set_observer(save_failure_observer, NULL);
	config_save_set_conflict_observer(conflict_observer, NULL);
	read_config();
	g_assert_true(xmms_first_run);
	apply_automatic_scale(2);
	cfg.player_x = 123;
	cfg.player_y = 45;
	save_config();
	g_assert_true(config_save_flush());
	g_assert_cmpuint(observer_conflicts->len, ==, 0);
	g_assert_cmpuint(save_failure_notices, ==, 0);
	g_assert_true(config_bool(path, "doublesize"));
	assert_config_int(path, "player_x", 123);
	config_save_set_observer(NULL, NULL);
	config_save_set_conflict_observer(NULL, NULL);
	config_save_shutdown_cleanup();
	g_free(path);
	teardown_profile(dir);
}

void register_config_sync_startup_tests(void)
{
	g_test_add_func("/config-sync/first-run-autoscale-layout-save",
			test_first_run_autoscale_layout_save);
}
