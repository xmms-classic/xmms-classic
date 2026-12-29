/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <string.h>

#include <glib/gstdio.h>

#include "xmms/main.h"
#include "xmms/main_internal.h"
#include "xmms/eq_gain.h"
#include "xmms/eq_presets.h"
#include "xmms/eq_store_format.h"
#include "cvr_default.h"
#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"
#include "eq-store-migration-support.h"

static gboolean marker_is(const ConfigFile *file, const gchar *section,
			  const gchar *key, const gchar *expected)
{
	gchar *value = NULL;
	gboolean present;

	present = xmms_cfg_read_string((ConfigFile *) file, (gchar *) section,
				       (gchar *) key, &value);
	if (!present)
		return FALSE;
	if (g_strcmp0(value, expected) != 0)
	{
		g_free(value);
		return FALSE;
	}
	g_free(value);
	return TRUE;
}


static void test_config_legacy_migration_restart(void)
{
	gchar *dir = setup_profile("config-legacy");
	gchar *path = profile_path(dir, "config");
	gchar *backup = backup_path(path);
	gchar *original, *backup_text;
	ConfigFile *file;
	gfloat expected_pre = 0.0f, expected_band = 0.0f;
	gfloat value = 0.0f;
	gint keep = 0;

	original = g_strdup("[xmms]\n"
			    "equalizer_preamp=10\n"
			    "equalizer_band0=-10\n"
			    "snap_distance=17\n"
			    "[unrelated]\nkeep=42\n");
	write_text(path, original);
	g_assert_true(eq_gain_legacy_to_db(10.0, &expected_pre));
	g_assert_true(eq_gain_legacy_to_db(-10.0, &expected_band));

	read_config();
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_preamp, expected_pre,
				       1e-5f);
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_bands[0],
				       expected_band, 1e-5f);
	g_assert_true(config_save_flush());

	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	g_assert_true(marker_is(file, "xmms",
				EQ_GAIN_FORMAT_CONFIG_KEY,
				EQ_GAIN_FORMAT_DB_V1_VALUE));
	g_assert_true(xmms_cfg_read_float(file, "xmms",
					  "equalizer_preamp", &value));
	g_assert_cmpfloat_with_epsilon(value, expected_pre, 1e-5f);
	g_assert_true(xmms_cfg_read_int(file, "unrelated", "keep", &keep));
	g_assert_cmpint(keep, ==, 42);
	xmms_cfg_free(file);
	backup_text = read_text(backup);
	g_assert_cmpstr(backup_text, ==, original);

	read_config();
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_preamp, expected_pre,
				       1e-5f);
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_bands[0],
				       expected_band, 1e-5f);
	g_free(backup_text);
	backup_text = read_text(backup);
	g_assert_cmpstr(backup_text, ==, original);
	g_free(backup_text);
	g_free(original);
	g_free(backup);
	g_free(path);
	teardown_profile(dir);
}

static void test_config_partial_and_future(void)
{
	gchar *dir = setup_profile("config-partial");
	gchar *path = profile_path(dir, "config");
	gchar *backup = backup_path(path);
	ConfigFile *file;
	gboolean exists;
	gfloat expected = 0.0f, value = 0.0f;
	gint snap = 0;
	guint i;

	write_text(path, "[xmms]\nequalizer_preamp=5\n");
	g_assert_true(eq_gain_legacy_to_db(5.0, &expected));
	read_config();
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_preamp, expected, 1e-5f);
	for (i = 0; i < 10; i++)
		g_assert_cmpfloat(cfg.equalizer_bands[i], ==, 0.0f);
	g_assert_true(config_save_flush());
	file = xmms_cfg_open_file(path);
	g_assert_true(marker_is(file, "xmms",
				EQ_GAIN_FORMAT_CONFIG_KEY,
				EQ_GAIN_FORMAT_DB_V1_VALUE));
	g_assert_true(xmms_cfg_read_float(file, "xmms",
					  "equalizer_band7", &value));
	g_assert_cmpfloat(value, ==, 0.0f);
	xmms_cfg_free(file);
	g_remove(backup);
	g_free(backup);
	g_free(path);
	teardown_profile(dir);

	dir = setup_profile("config-future");
	path = profile_path(dir, "config");
	backup = backup_path(path);
	write_text(path, "[xmms]\n"
		   "equalizer_gain_format=future-v9\n"
		   "equalizer_preamp=3\n"
		   "snap_distance=10\n"
		   "[unrelated]\nkeep=7\n");
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*unsupported equalizer gain format 'future-v9'*");
	read_config();
	g_test_assert_expected_messages();
	g_assert_cmpint(cfg.snap_distance, ==, 10);
	cfg.snap_distance = 21;
	save_config();
	g_assert_true(config_save_flush());
	file = xmms_cfg_open_file(path);
	g_assert_true(marker_is(file, "xmms",
				EQ_GAIN_FORMAT_CONFIG_KEY, "future-v9"));
	g_assert_true(xmms_cfg_read_float(file, "xmms",
					  "equalizer_preamp", &value));
	g_assert_cmpfloat(value, ==, 3.0f);
	g_assert_true(xmms_cfg_read_int(file, "xmms", "snap_distance", &snap));
	g_assert_cmpint(snap, ==, 21);
	xmms_cfg_free(file);
	exists = g_file_test(backup, G_FILE_TEST_EXISTS);
	g_assert_false(exists);
	g_free(backup);
	g_free(path);
	teardown_profile(dir);
}

static void test_config_interrupted_backup_recovers(void)
{
	gchar *dir = setup_profile("config-interrupted");
	gchar *path = profile_path(dir, "config");
	gchar *backup = backup_path(path);
	gchar *original, *current;
	gfloat expected = 0.0f;
	ConfigFile *file;

	original = g_strdup("[xmms]\nequalizer_preamp=8\n");
	write_text(path, original);
	g_assert_cmpint(g_mkdir(backup, 0700), ==, 0);
	g_assert_true(eq_gain_legacy_to_db(8.0, &expected));
	read_config();
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_preamp, expected, 1e-5f);
	g_assert_false(config_save_flush());
	current = read_text(path);
	g_assert_cmpstr(current, ==, original);
	g_free(current);
	g_assert_cmpint(g_rmdir(backup), ==, 0);
	config_save_retry();
	g_assert_true(config_save_flush());
	file = xmms_cfg_open_file(path);
	g_assert_true(marker_is(file, "xmms",
				EQ_GAIN_FORMAT_CONFIG_KEY,
				EQ_GAIN_FORMAT_DB_V1_VALUE));
	xmms_cfg_free(file);
	current = read_text(backup);
	g_assert_cmpstr(current, ==, original);
	g_free(current);
	g_free(original);
	g_free(backup);
	g_free(path);
	teardown_profile(dir);
}

static void test_config_non_editing_save_twice_preserves(void)
{
	gchar *dir = setup_profile("config-non-editing");
	gchar *path = profile_path(dir, "config");
	ConfigFile *file;
	gfloat preamp = 0.0f;
	gint snap = 0;
	guint i;

	write_text(path, "[xmms]\n"
		   "equalizer_gain_format=db-v1\n"
		   "equalizer_preamp=0\n"
		   "snap_distance=17\n");
	read_config();
	write_text(path, "[xmms]\n"
		   "equalizer_gain_format=db-v1\n"
		   "equalizer_preamp=5\n"
		   "snap_distance=17\n");
	for (i = 0; i < 2; i++)
	{
		save_config();
		g_assert_true(config_save_flush());
		file = xmms_cfg_open_file(path);
		g_assert_nonnull(file);
		g_assert_true(marker_is(file, "xmms",
					EQ_GAIN_FORMAT_CONFIG_KEY,
					EQ_GAIN_FORMAT_DB_V1_VALUE));
		g_assert_true(xmms_cfg_read_float(file, "xmms",
						  "equalizer_preamp",
						  &preamp));
		g_assert_cmpfloat(preamp, ==, 5.0f);
		g_assert_true(xmms_cfg_read_int(file, "xmms", "snap_distance",
						&snap));
		g_assert_cmpint(snap, ==, 17);
		xmms_cfg_free(file);
	}
	g_assert_cmpfloat(cfg.equalizer_preamp, ==, 0.0f);
	g_free(path);
	teardown_profile(dir);
}

int main(int argc, char **argv)
{
	GError *error = NULL;
	int ret;

	runtime_root = g_dir_make_tmp("xmms-eq-store-migration-XXXXXX",
				      &error);
	g_assert_no_error(error);
	g_assert_nonnull(runtime_root);
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/eq-store-migration/config-legacy-restart",
			test_config_legacy_migration_restart);
	g_test_add_func("/eq-store-migration/config-partial-future",
			test_config_partial_and_future);
	g_test_add_func("/eq-store-migration/config-interrupted-backup",
			test_config_interrupted_backup_recovers);
	g_test_add_func("/eq-store-migration/config-non-editing-save-twice",
			test_config_non_editing_save_twice_preserves);
	g_test_add_func("/eq-store-migration/preset-legacy-restart",
			test_preset_migration_restart_and_backup);
	g_test_add_func("/eq-store-migration/preset-concurrent-newer",
			test_preset_concurrent_migration_preserves_newer);
	g_test_add_func("/eq-store-migration/preset-interrupted-save",
			test_preset_interrupted_save_recovers);
	g_test_add_func("/eq-store-migration/external-only-on-save",
			test_external_preset_changes_only_on_save);
	g_test_add_func("/eq-store-migration/preset-gap-recovery",
			test_preset_gap_recovers_and_blocks_auto_migration);
	ret = g_test_run();
	remove_tree(runtime_root);
	g_free(runtime_root);
	if (skin)
	{
		g_free(skin->path);
		g_free(skin);
	}
	return ret;
}
