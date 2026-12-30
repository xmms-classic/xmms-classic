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
#include "test-config-sync-support.h"
#include "test-config-sync-conflict.h"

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

static void test_external_edit_survives_repeated_saves(void)
{
	gchar *dir = setup_profile("merge-journal-lifecycle");
	gchar *path = profile_path(dir, "config");
	gchar *journal_path = g_strconcat(path, ".sync", NULL);
	ConfigFile *stale;

	write_text(path, initial_config);
	read_config();
	set_int_value(path, "snap_distance", 30);
	cfg.dim_titlebar = TRUE;
	save_config();
	g_assert_true(config_save_flush());
	assert_config_int(path, "snap_distance", 30);
	assert_config_bool(path, "dim_titlebar", TRUE);
	assert_journal_int(path, "snap_distance", 30);

	save_config();
	g_assert_true(config_save_flush());
	assert_config_int(path, "snap_distance", 30);
	assert_journal_int(path, "snap_distance", 30);

	stale = xmms_cfg_new();
	xmms_cfg_write_int(stale, "xmms", "snap_distance", 99);
	g_assert_true(xmms_cfg_write_file(stale, journal_path));
	xmms_cfg_free(stale);
	save_config();
	g_assert_true(config_save_flush());
	assert_journal_int(path, "snap_distance", 30);
	assert_config_int(path, "snap_distance", 30);

	g_free(journal_path);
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

static void run_child(gint ready_fd, gint which)
{
	gboolean ok;
	gchar ready = 'r';
	gchar result = 'n';
	gfloat preamp = 0.0f;
	gfloat band0 = 0.0f;
	ConfigFile *disk;
	gchar *config_path = xmms_user_path("config");
	gchar *dir = g_path_get_dirname(config_path);
	gchar *guard_path = g_build_filename(dir, "readback.lock", NULL);
	gint guard_fd = open(guard_path, O_CREAT | O_RDWR | O_CLOEXEC, 0600);

	g_free(guard_path);
	g_free(dir);
	g_log_set_always_fatal((GLogLevelFlags) 0);
	config_sync_clear_captured_debug();
	read_config();
	if (write(ready_fd, &ready, 1) != 1)
		_exit(2);
	if (guard_fd < 0 || flock(guard_fd, LOCK_EX) != 0)
		_exit(5);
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
	ok = config_save_flush();
	if (!ok)
		_exit(3);
	if (config_sync_saw_captured_debug("Equalizer gain conflict"))
		result = 'c';
	disk = xmms_cfg_open_file(config_path);
	if (!disk || !xmms_cfg_read_float(disk, "xmms", "equalizer_preamp",
					  &preamp) ||
	    !xmms_cfg_read_float(disk, "xmms", "equalizer_band0", &band0) ||
	    fabsf(cfg.equalizer_preamp - preamp) > 1e-5f ||
	    fabsf(cfg.equalizer_bands[0] - band0) > 1e-5f)
		result = 'e';
	if (disk)
		xmms_cfg_free(disk);
	flock(guard_fd, LOCK_UN);
	close(guard_fd);
	g_free(config_path);
	if (write(ready_fd, &result, 1) != 1)
		_exit(4);
	_exit(0);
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
	gchar result;
	gint status;
	gint i;
	gint conflicts = 0;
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
			run_child(pipes[i][1], i);
			_exit(4);
		}
		close(pipes[i][1]);
	}
	for (i = 0; i < 2; i++)
	{
		gssize got = read(pipes[i][0], &ready, 1);

		g_assert_cmpint(got, ==, 1);
	}
	close(lock_fd);
	for (i = 0; i < 2; i++)
	{
		gssize got = read(pipes[i][0], &result, 1);

		g_assert_cmpint(got, ==, 1);
		close(pipes[i][0]);
		g_assert_cmpint(result, !=, 'e');
		if (result == 'c')
			conflicts++;
	}
	g_assert_cmpint(conflicts, <=, 1);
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

void register_config_sync_eq_tests(void);
void register_config_sync_order_tests(void);
void register_config_sync_order_recovery_tests(void);
void register_config_sync_startup_tests(void);
void register_config_sync_update_tests(void);
void register_config_general_update_tests(void);
void register_config_sync_input_plugin_tests(void);

int main(int argc, char **argv)
{
	runtime_root = g_dir_make_tmp("xmms-config-sync-XXXXXX", NULL);
	g_assert_nonnull(runtime_root);
	g_test_init(&argc, &argv, NULL);
	config_sync_debug_capture_init();
	g_test_add_func("/config-sync/independent-edits-merge",
			test_independent_edits_merge);
	g_test_add_func("/config-sync/external-edit-repeated-saves",
			test_external_edit_survives_repeated_saves);
	g_test_add_func("/config-sync/journal-write-failure",
			test_journal_write_failure_surfaced);
	g_test_add_func("/config-sync/journal-failure-shutdown",
			test_journal_failure_during_shutdown);
	register_config_sync_conflict_tests();
	g_test_add_func("/config-sync/eq-migration-stale-snapshot",
			test_eq_migration_stale_snapshot);
	g_test_add_func("/config-sync/eq-migration-two-processes",
			test_first_run_eq_migration_two_processes);
	register_config_sync_eq_tests();
	register_config_sync_order_tests();
	register_config_sync_order_recovery_tests();
	register_config_sync_startup_tests();
	register_config_sync_update_tests();
	register_config_general_update_tests();
	register_config_sync_input_plugin_tests();
	{
		gint result = g_test_run();

		remove_tree(runtime_root);
		g_free(runtime_root);
		config_sync_debug_capture_finish();
		if (skin)
		{
			g_free(skin->path);
			g_free(skin);
		}
		return result;
	}
}
