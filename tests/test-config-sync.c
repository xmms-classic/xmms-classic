/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <fcntl.h>
#include <math.h>
#include <string.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>

#include <glib/gstdio.h>

#include "xmms/main.h"
#include "xmms/main_internal.h"
#include "xmms/config_eq.h"
#include "xmms/config_persist.h"
#include "xmms/eq_gain.h"
#include "xmms/eq_store_format.h"
#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"
#include "config-persist-test-support.h"
#include "eq-store-migration-support.h"

static const gchar initial_config[] =
	"[xmms]\n"
	"equalizer_gain_format=db-v1\n"
	"equalizer_preamp=0\n"
	"dim_titlebar=FALSE\n"
	"snap_distance=10\n"
	"playlist_font=test-font\n"
	"pause_between_songs_time=2\n"
	"show_numbers_in_pl=TRUE\n"
	"[coverviewerxp]\n"
	"coverviewerxp_default_applied=TRUE\n";

static void set_int_value(const gchar *path, const gchar *key, gint value)
{
	ConfigFile *file = xmms_cfg_open_file((gchar *) path);
	ConfigFile *journal;
	gchar *journal_path = g_strconcat(path, ".sync", NULL);
	gchar *text = g_strdup_printf("%d", value);

	g_assert_nonnull(file);
	xmms_cfg_write_string(file, "xmms", (gchar *) key, text);
	g_assert_true(xmms_cfg_write_file(file, (gchar *) path));
	xmms_cfg_free(file);
	journal = xmms_cfg_open_file(journal_path);
	if (!journal)
		journal = xmms_cfg_new();
	xmms_cfg_write_string(journal, "xmms", (gchar *) key, text);
	g_assert_true(xmms_cfg_write_file(journal, journal_path));
	xmms_cfg_free(journal);
	g_free(text);
	g_free(journal_path);
}

static void assert_config_int(const gchar *path, const gchar *key,
			      gint expected)
{
	ConfigFile *file = xmms_cfg_open_file((gchar *) path);
	gint value = G_MININT;

	g_assert_nonnull(file);
	g_assert_true(xmms_cfg_read_int(file, "xmms", (gchar *) key, &value));
	g_assert_cmpint(value, ==, expected);
	xmms_cfg_free(file);
}

static void assert_config_string(const gchar *path, const gchar *key,
				 const gchar *expected)
{
	ConfigFile *file = xmms_cfg_open_file((gchar *) path);
	gchar *value = NULL;

	g_assert_nonnull(file);
	g_assert_true(xmms_cfg_read_string(file, "xmms", (gchar *) key,
					   &value));
	g_assert_cmpstr(value, ==, expected);
	g_free(value);
	xmms_cfg_free(file);
}

static void assert_config_bool(const gchar *path, const gchar *key,
			       gboolean expected)
{
	ConfigFile *file = xmms_cfg_open_file((gchar *) path);
	gboolean value = !expected;

	g_assert_nonnull(file);
	g_assert_true(xmms_cfg_read_boolean(file, "xmms", (gchar *) key,
					    &value));
	g_assert_cmpint(value, ==, expected);
	xmms_cfg_free(file);
}

static void test_independent_edits_merge(void)
{
	gchar *dir = setup_profile("merge-independent");
	gchar *path = profile_path(dir, "config");

	write_text(path, initial_config);
	read_config();
	cfg.dim_titlebar = TRUE;
	save_config();
	g_assert_true(config_save_flush());
	assert_config_bool(path, "dim_titlebar", TRUE);

	set_int_value(path, "snap_distance", 25);
	g_free(cfg.playlist_font);
	cfg.playlist_font = g_strdup("mono");
	save_config();
	g_assert_true(config_save_flush());
	assert_config_string(path, "playlist_font", "mono");
	assert_config_int(path, "snap_distance", 25);
	assert_config_bool(path, "dim_titlebar", TRUE);

	g_free(path);
	teardown_profile(dir);
}

static void test_same_key_conflict_keeps_saved(void)
{
	gchar *dir = setup_profile("merge-conflict");
	gchar *path = profile_path(dir, "config");

	write_text(path, initial_config);
	read_config();
	cfg.snap_distance = 40;
	set_int_value(path, "snap_distance", 25);
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*Shared setting conflict for xmms.snap_distance*");
	save_config();
	g_assert_true(config_save_flush());
	g_test_assert_expected_messages();
	assert_config_int(path, "snap_distance", 25);

	g_free(path);
	teardown_profile(dir);
}

static void test_stale_snapshot_detected(void)
{
	gchar *dir = setup_profile("merge-stale");
	gchar *path = profile_path(dir, "config");
	gint lock_fd;

	write_text(path, initial_config);
	read_config();
	lock_fd = open(dir, O_RDONLY | O_CLOEXEC);
	g_assert_cmpint(lock_fd, >=, 0);
	{
		gint locked = flock(lock_fd, LOCK_EX);

		g_assert_cmpint(locked, ==, 0);
	}
	cfg.snap_distance = 40;
	save_config();
	g_usleep(100000);
	set_int_value(path, "snap_distance", 25);
	close(lock_fd);
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*Shared setting conflict for xmms.snap_distance*");
	g_assert_true(config_save_flush());
	g_test_assert_expected_messages();
	assert_config_int(path, "snap_distance", 25);

	g_free(path);
	teardown_profile(dir);
}

static void test_eq_curve_group_conflict(void)
{
	gchar *dir = setup_profile("eq-group-conflict");
	gchar *path = profile_path(dir, "config");
	ConfigFile *file;
	ConfigEqSnapshot first, second;
	gfloat zero[CONFIG_EQ_BANDS] = { 0 };
	gfloat curve_a[CONFIG_EQ_BANDS];
	gfloat curve_b[CONFIG_EQ_BANDS];
	gfloat value = 0.0f;
	gint i;

	write_text(path, "[xmms]\nequalizer_gain_format=db-v1\n"
		   "equalizer_preamp=0\n"
		   "snap_distance=10\n");
	for (i = 0; i < CONFIG_EQ_BANDS; i++)
	{
		curve_a[i] = 0.5f * (i + 1);
		curve_b[i] = -0.25f * (i + 1);
	}
	read_config();
	config_eq_snapshot_prepare(&first, 1.5f, curve_a);
	config_eq_snapshot_prepare(&second, 2.5f, curve_b);
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	g_assert_true(config_eq_snapshot_apply(&first, path, TRUE, file));
	g_assert_true(eq_store_write_config_atomic(file, path, NULL));
	xmms_cfg_free(file);
	config_eq_snapshot_complete(&first, TRUE);
	config_eq_snapshot_clear(&first);

	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*Equalizer gain conflict*");
	g_assert_true(config_eq_snapshot_apply(&second, path, TRUE, file));
	g_test_assert_expected_messages();
	g_assert_true(eq_store_write_config_atomic(file, path, NULL));
	xmms_cfg_free(file);
	config_eq_snapshot_clear(&second);

	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	g_assert_true(xmms_cfg_read_float(file, "xmms", "equalizer_preamp",
					  &value));
	g_assert_cmpfloat(value, ==, 1.5f);
	for (i = 0; i < CONFIG_EQ_BANDS; i++)
	{
		gchar key[24];

		g_snprintf(key, sizeof (key), "equalizer_band%d", i);
		g_assert_true(xmms_cfg_read_float(file, "xmms", key, &value));
		g_assert_cmpfloat_with_epsilon(value, curve_a[i], 1e-5f);
	}
	{
		gchar *marker = NULL;

		g_assert_true(xmms_cfg_read_string(file, "xmms",
						   EQ_GAIN_FORMAT_CONFIG_KEY,
						   &marker));
		g_assert_cmpstr(marker, ==, EQ_GAIN_FORMAT_DB_V1_VALUE);
		g_free(marker);
	}
	xmms_cfg_free(file);
	assert_config_int(path, "snap_distance", 10);
	(void) zero;
	g_free(path);
	teardown_profile(dir);
}

static const gchar legacy_config[] =
	"[xmms]\n"
	"equalizer_preamp=10\n"
	"equalizer_band0=-10\n"
	"snap_distance=10\n"
	"dim_titlebar=FALSE\n"
	"playlist_font=test-font\n"
	"pause_between_songs_time=2\n"
	"show_numbers_in_pl=TRUE\n"
	"[coverviewerxp]\n"
	"coverviewerxp_default_applied=TRUE\n";

static void run_child(gint ready_fd, const gchar *profile, gint which)
{
	gboolean ok;
	gchar ready = 'r';

	g_log_set_always_fatal((GLogLevelFlags) 0);
	read_config();
	if (which == 0)
	{
		cfg.equalizer_preamp = 3.0f;
		cfg.equalizer_bands[0] = -2.0f;
		cfg.dim_titlebar = TRUE;
		cfg.snap_distance = 21;
	}
	else
	{
		cfg.equalizer_preamp = -4.0f;
		cfg.equalizer_bands[0] = 1.0f;
		cfg.pause_between_songs_time = 7;
		cfg.show_numbers_in_pl = FALSE;
	}
	save_config();
	if (write(ready_fd, &ready, 1) != 1)
		_exit(2);
	ok = config_save_flush();
	_exit(ok ? 0 : 3);
}

static void test_first_run_eq_migration_two_processes(void)
{
	gchar *dir = setup_profile("eq-migration-two-process");
	gchar *path = profile_path(dir, "config");
	gchar *backup = backup_path(path);
	gchar *contents;
	gint lock_fd;
	gint pipes[2][2];
	GPid children[2];
	gchar ready;
	gint status;
	gint i;
	gfloat preamp = 0.0f;
	gfloat band0 = 0.0f;
	gboolean curve_a;
	ConfigFile *file;

	config_save_shutdown_cleanup();
	write_text(path, legacy_config);
	lock_fd = open(dir, O_RDONLY | O_CLOEXEC);
	g_assert_cmpint(lock_fd, >=, 0);
	{
		gint locked = flock(lock_fd, LOCK_EX);

		g_assert_cmpint(locked, ==, 0);
	}
	for (i = 0; i < 2; i++)
	{
		gint made_pipe = pipe(pipes[i]);

		g_assert_cmpint(made_pipe, ==, 0);
		children[i] = fork();
		g_assert_cmpint(children[i], >=, 0);
		if (children[i] == 0)
		{
			close(lock_fd);
			close(pipes[i][0]);
			run_child(pipes[i][1], dir, i);
			_exit(4);
		}
		close(pipes[i][1]);
	}
	for (i = 0; i < 2; i++)
	{
		gssize got = read(pipes[i][0], &ready, 1);

		g_assert_cmpint(got, ==, 1);
		close(pipes[i][0]);
	}
	close(lock_fd);
	for (i = 0; i < 2; i++)
	{
		pid_t reaped = waitpid(children[i], &status, 0);
		gboolean exited;
		gint code;

		g_assert_cmpint(reaped, ==, children[i]);
		exited = WIFEXITED(status);
		code = exited ? WEXITSTATUS(status) : -1;
		g_assert_true(exited);
		g_assert_cmpint(code, ==, 0);
	}
	contents = read_text(backup);
	g_assert_cmpstr(contents, ==, legacy_config);
	g_free(contents);
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	{
		gchar *marker = NULL;

		g_assert_true(xmms_cfg_read_string(file, "xmms",
						   EQ_GAIN_FORMAT_CONFIG_KEY,
						   &marker));
		g_assert_cmpstr(marker, ==, EQ_GAIN_FORMAT_DB_V1_VALUE);
		g_free(marker);
	}
	g_assert_true(xmms_cfg_read_float(file, "xmms", "equalizer_preamp",
					  &preamp));
	g_assert_true(xmms_cfg_read_float(file, "xmms", "equalizer_band0",
					  &band0));
	curve_a = fabsf(preamp - 3.0f) < 1e-5f &&
		fabsf(band0 + 2.0f) < 1e-5f;
	g_assert_true(curve_a ||
		      (fabsf(preamp + 4.0f) < 1e-5f &&
		       fabsf(band0 - 1.0f) < 1e-5f));
	for (i = 1; i < CONFIG_EQ_BANDS; i++)
	{
		gchar key[24];
		gfloat band = 1.0f;

		g_snprintf(key, sizeof (key), "equalizer_band%d", i);
		g_assert_true(xmms_cfg_read_float(file, "xmms", key, &band));
		g_assert_cmpfloat(band, ==, 0.0f);
	}
	xmms_cfg_free(file);
	assert_config_bool(path, "dim_titlebar", TRUE);
	assert_config_int(path, "snap_distance", 21);
	assert_config_int(path, "pause_between_songs_time", 7);
	assert_config_bool(path, "show_numbers_in_pl", FALSE);
	assert_config_string(path, "playlist_font", "test-font");

	g_free(backup);
	g_free(path);
	teardown_profile(dir);
}

int main(int argc, char **argv)
{
	runtime_root = g_dir_make_tmp("xmms-config-sync-XXXXXX", NULL);
	g_assert_nonnull(runtime_root);
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/config-sync/independent-edits-merge",
			test_independent_edits_merge);
	g_test_add_func("/config-sync/same-key-conflict",
			test_same_key_conflict_keeps_saved);
	g_test_add_func("/config-sync/stale-snapshot",
			test_stale_snapshot_detected);
	g_test_add_func("/config-sync/eq-curve-group",
			test_eq_curve_group_conflict);
	g_test_add_func("/config-sync/eq-migration-two-processes",
			test_first_run_eq_migration_two_processes);
	{
		gint result = g_test_run();

		remove_tree(runtime_root);
		g_free(runtime_root);
		if (skin)
		{
			g_free(skin->path);
			g_free(skin);
		}
		return result;
	}
}
