/*
 * Shared equalizer curve ordering tests.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <fcntl.h>
#include <string.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>

#include <glib/gstdio.h>

#include "xmms/main.h"
#include "xmms/main_internal.h"
#include "xmms/config_eq.h"
#include "xmms/config_order.h"
#include "xmms/config_save.h"
#include "xmms/eq_gain.h"
#include "xmms/eq_store_format.h"
#include "libxmms/configfile.h"
#include "test-config-sync-support.h"
#include "test-config-sync-order-support.h"

static const gchar *curve_key(gint index)
{
	static const gchar *const keys[] = {
		"equalizer_gain_format", "equalizer_preamp",
		"equalizer_band0", "equalizer_band1", "equalizer_band2",
		"equalizer_band3", "equalizer_band4", "equalizer_band5",
		"equalizer_band6", "equalizer_band7", "equalizer_band8",
		"equalizer_band9"
	};

	return keys[index];
}

static void expected_curve(gint variant, gfloat *preamp, gfloat bands[10])
{
	gint i;

	if (variant == 1)
	{
		*preamp = 1.5f;
		for (i = 0; i < 10; i++)
			bands[i] = 0.5f * (i + 1);
	}
	else
	{
		*preamp = -2.25f;
		for (i = 0; i < 10; i++)
			bands[i] = -0.25f * (i + 1);
	}
}

static void assert_saved_curve(const gchar *path, gint variant)
{
	ConfigFile *file = xmms_cfg_open_file((gchar *) path);
	gfloat preamp = 0.0f;
	gfloat bands[10];
	gchar *marker = NULL;
	gchar key[24];
	gint i;

	g_assert_nonnull(file);
	g_assert_true(xmms_cfg_read_string(file, "xmms",
					   (gchar *) curve_key(0),
					   &marker));
	g_assert_cmpstr(marker, ==, EQ_GAIN_FORMAT_DB_V1_VALUE);
	g_free(marker);
	expected_curve(variant, &preamp, bands);
	{
		gfloat saved = 0.0f;

		g_assert_true(xmms_cfg_read_float(file, "xmms",
						  "equalizer_preamp", &saved));
		g_assert_cmpfloat_with_epsilon(saved, preamp, 1e-5f);
	}
	for (i = 0; i < 10; i++)
	{
		gfloat saved = 0.0f;

		g_snprintf(key, sizeof (key), "equalizer_band%d", i);
		g_assert_true(xmms_cfg_read_float(file, "xmms", key, &saved));
		g_assert_cmpfloat_with_epsilon(saved, bands[i], 1e-5f);
	}
	xmms_cfg_free(file);
}

static void assert_uniform_curve_orders(const gchar *path)
{
	ConfigEditOrder *first = NULL;
	gint i;

	for (i = 0; i < 12; i++)
	{
		ConfigEditOrder *order = order_journal_order(path, "xmms",
							     curve_key(i));

		g_assert_nonnull(order);
		if (!first)
			first = order;
		else
		{
			g_assert_cmpint(config_edit_order_compare(first,
								  order), ==,
					0);
			config_edit_order_free(order);
		}
	}
	config_edit_order_free(first);
}

static void assert_live_curve(gint variant)
{
	gfloat preamp = 0.0f;
	gfloat bands[10];

	expected_curve(variant, &preamp, bands);
	g_assert_cmpfloat_with_epsilon(cfg.equalizer_preamp, preamp, 1e-5f);
	for (gint i = 0; i < 10; i++)
		g_assert_cmpfloat_with_epsilon(cfg.equalizer_bands[i],
					       bands[i], 1e-5f);
}

static void test_eq_curve_reverse_write_order(void)
{
	gchar *dir = setup_profile("order-eq-reverse");
	gchar *path = profile_path(dir, "config");
	SyncChild a;
	SyncChild b;

	config_save_shutdown_cleanup();
	write_text(path, order_initial_config);
	a = order_spawn_child(0, FALSE, TRUE);
	b = order_spawn_child(1, FALSE, FALSE);
	order_child_edit_curve(&a, 1);
	order_child_edit_dim(&a, TRUE);
	order_child_edit_curve(&b, 2);
	order_child_edit_snap(&b, 30);
	order_child_save_blocked_start(&a);
	g_assert_cmpint(order_child_save_flush(&b), ==, 1);
	assert_saved_curve(path, 2);
	order_assert_config_int(path, "snap_distance", 30);
	order_child_release_blocked(&a);
	g_assert_cmpint(order_child_flush_result(&a), ==, 1);
	assert_saved_curve(path, 2);
	order_assert_config_int(path, "snap_distance", 30);
	{
		ConfigFile *file = xmms_cfg_open_file(path);
		gboolean dim = FALSE;

		g_assert_nonnull(file);
		g_assert_true(xmms_cfg_read_boolean(file, "xmms",
						    "dim_titlebar", &dim));
		g_assert_true(dim);
		xmms_cfg_free(file);
	}
	assert_uniform_curve_orders(path);
	order_child_close(&a);
	order_child_close(&b);

	config_save_shutdown_cleanup();
	read_config();
	assert_live_curve(2);
	config_save_shutdown_cleanup();
	g_free(path);
	teardown_profile(dir);
}

static void test_eq_curve_retry_loses_to_newer(void)
{
	gchar *dir = setup_profile("order-eq-retry");
	gchar *path = profile_path(dir, "config");
	SyncChild a;
	SyncChild b;

	config_save_shutdown_cleanup();
	write_text(path, order_initial_config);
	a = order_spawn_child(0, TRUE, FALSE);
	b = order_spawn_child(1, FALSE, FALSE);
	order_child_edit_curve(&a, 1);
	order_child_edit_dim(&a, TRUE);
	g_assert_cmpint(order_child_save_flush(&a), ==, 0);
	order_child_edit_curve(&b, 2);
	order_child_edit_snap(&b, 30);
	g_assert_cmpint(order_child_save_flush(&b), ==, 1);
	assert_saved_curve(path, 2);
	g_assert_cmpint(order_child_retry_flush(&a), ==, 1);
	assert_saved_curve(path, 2);
	order_assert_config_int(path, "snap_distance", 30);
	{
		ConfigFile *file = xmms_cfg_open_file(path);
		gboolean dim = FALSE;

		g_assert_nonnull(file);
		g_assert_true(xmms_cfg_read_boolean(file, "xmms",
						    "dim_titlebar", &dim));
		g_assert_true(dim);
		xmms_cfg_free(file);
	}
	assert_uniform_curve_orders(path);
	order_child_close(&a);
	order_child_close(&b);
	g_free(path);
	teardown_profile(dir);
}

static void test_eq_curve_latest_writes_last(void)
{
	gchar *dir = setup_profile("order-eq-latest");
	gchar *path = profile_path(dir, "config");
	SyncChild a;
	SyncChild b;

	write_text(path, order_initial_config);
	a = order_spawn_child(0, FALSE, FALSE);
	b = order_spawn_child(1, FALSE, FALSE);
	order_child_edit_curve(&a, 1);
	order_child_edit_curve(&b, 2);
	g_assert_cmpint(order_child_save_flush(&a), ==, 1);
	assert_saved_curve(path, 1);
	g_assert_cmpint(order_child_save_flush(&b), ==, 1);
	assert_saved_curve(path, 2);
	assert_uniform_curve_orders(path);
	order_child_close(&a);
	order_child_close(&b);
	g_free(path);
	teardown_profile(dir);
}

static void migration_child(gint ready_fd)
{
	gchar ready = 'r';
	gchar result = 'n';
	gfloat preamp = 0.0f;
	gfloat band0 = 0.0f;
	gfloat expected_preamp = 0.0f;
	gfloat expected_band0 = 0.0f;
	ConfigFile *disk;

	g_log_set_always_fatal((GLogLevelFlags) 0);
	read_config();
	if (write(ready_fd, &ready, 1) != 1)
		_exit(2);
	if (!config_save_flush())
		_exit(3);
	if (!eq_gain_legacy_to_db(10.0, &expected_preamp) ||
	    !eq_gain_legacy_to_db(-10.0, &expected_band0))
		_exit(4);
	disk = xmms_cfg_open_file(xmms_user_path("config"));
	if (!disk ||
	    !xmms_cfg_read_float(disk, "xmms", "equalizer_preamp", &preamp) ||
	    !xmms_cfg_read_float(disk, "xmms", "equalizer_band0", &band0) ||
	    fabsf(cfg.equalizer_preamp - preamp) > 1e-5f ||
	    fabsf(cfg.equalizer_bands[0] - band0) > 1e-5f ||
	    fabsf(preamp - expected_preamp) > 1e-5f ||
	    fabsf(band0 - expected_band0) > 1e-5f)
		result = 'e';
	else
		result = 'o';
	if (disk)
		xmms_cfg_free(disk);
	if (write(ready_fd, &result, 1) != 1)
		_exit(5);
	_exit(0);
}

static void test_eq_migration_stale_replay(void)
{
	gchar *dir = setup_profile("eq-migration-replay");
	gchar *path = profile_path(dir, "config");
	gchar *backup = backup_path(path);
	gchar *legacy = g_strdup("[xmms]\nequalizer_preamp=10\n"
				 "equalizer_band0=-10\n");
	gchar *contents;
	gint lock_fd;
	gint pipes[2][2];
	GPid children[2];
	gchar byte;
	gssize got;
	gint status;
	gint i;
	gint made;
	gfloat expected_preamp = 0.0f;
	gfloat expected_band0 = 0.0f;
	ConfigFile *file;

	config_save_shutdown_cleanup();
	write_text(path, legacy);
	g_assert_true(eq_gain_legacy_to_db(10.0, &expected_preamp));
	g_assert_true(eq_gain_legacy_to_db(-10.0, &expected_band0));
	lock_fd = order_lock_dir(dir);
	for (i = 0; i < 2; i++)
	{
		made = pipe(pipes[i]);
		g_assert_cmpint(made, ==, 0);
		children[i] = fork();
		g_assert_cmpint(children[i], >=, 0);
		if (children[i] == 0)
		{
			close(lock_fd);
			close(pipes[i][0]);
			migration_child(pipes[i][1]);
			_exit(6);
		}
		close(pipes[i][1]);
	}
	for (i = 0; i < 2; i++)
	{
		got = read(pipes[i][0], &byte, 1);
		g_assert_cmpint(got, ==, 1);
	}
	close(lock_fd);
	for (i = 0; i < 2; i++)
	{
		got = read(pipes[i][0], &byte, 1);
		g_assert_cmpint(got, ==, 1);
		g_assert_cmpint(byte, ==, 'o');
		close(pipes[i][0]);
	}
	for (i = 0; i < 2; i++)
	{
		pid_t reaped = waitpid(children[i], &status, 0);
		gboolean exited;

		g_assert_cmpint(reaped, ==, children[i]);
		exited = WIFEXITED(status);
		g_assert_true(exited);
		made = exited ? WEXITSTATUS(status) : -1;
		g_assert_cmpint(made, ==, 0);
	}
	contents = read_text(backup);
	g_assert_cmpstr(contents, ==, legacy);
	g_free(contents);
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	{
		gchar *marker = NULL;
		gfloat preamp = 0.0f;
		gfloat band0 = 0.0f;

		g_assert_true(xmms_cfg_read_string(file, "xmms",
						   EQ_GAIN_FORMAT_CONFIG_KEY,
						   &marker));
		g_assert_cmpstr(marker, ==, EQ_GAIN_FORMAT_DB_V1_VALUE);
		g_free(marker);
		g_assert_true(xmms_cfg_read_float(file, "xmms",
						  "equalizer_preamp",
						  &preamp));
		g_assert_true(xmms_cfg_read_float(file, "xmms",
						  "equalizer_band0", &band0));
		g_assert_cmpfloat_with_epsilon(preamp, expected_preamp, 1e-5f);
		g_assert_cmpfloat_with_epsilon(band0, expected_band0, 1e-5f);
	}
	for (i = 1; i < CONFIG_EQ_BANDS; i++)
	{
		gchar key[24];
		gfloat band = 1.0f;

		g_snprintf(key, sizeof (key), "equalizer_band%d", i);
		g_assert_true(xmms_cfg_read_float(file, "xmms", key, &band));
		g_assert_cmpfloat(band, ==, 0.0f);
	}
	xmms_cfg_free(file);
	assert_uniform_curve_orders(path);
	g_free(legacy);
	g_free(backup);
	g_free(path);
	teardown_profile(dir);
}

void register_config_sync_eq_tests(void);
void register_config_sync_eq_tests(void)
{
	g_test_add_func("/config-sync/eq-curve-reverse-order",
			test_eq_curve_reverse_write_order);
	g_test_add_func("/config-sync/eq-curve-retry-loses",
			test_eq_curve_retry_loses_to_newer);
	g_test_add_func("/config-sync/eq-curve-latest-writes-last",
			test_eq_curve_latest_writes_last);
	g_test_add_func("/config-sync/eq-migration-stale-replay",
			test_eq_migration_stale_replay);
}
