/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#ifndef XMMS_TEST_CONFIG_SYNC_SUPPORT_H
#define XMMS_TEST_CONFIG_SYNC_SUPPORT_H

#include <math.h>
#include <string.h>

#include <glib.h>
#include <glib/gstdio.h>

#include "xmms/main.h"
#include "xmms/main_internal.h"
#include "xmms/config_eq.h"
#include "xmms/config_persist.h"
#include "xmms/config_save.h"
#include "xmms/eq_gain.h"
#include "xmms/eq_store_format.h"
#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"
#include "config-persist-test-support.h"
#include "eq-store-migration-support.h"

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

static void assert_journal_int(const gchar *path, const gchar *key,
			       gint expected)
{
	gchar *journal_path = g_strconcat(path, ".sync", NULL);
	ConfigFile *file = xmms_cfg_open_file(journal_path);
	gint value = G_MININT;

	g_assert_nonnull(file);
	g_assert_true(xmms_cfg_read_int(file, "xmms", (gchar *) key, &value));
	g_assert_cmpint(value, ==, expected);
	xmms_cfg_free(file);
	g_free(journal_path);
}

static void assert_journal_bool(const gchar *path, const gchar *key,
				gboolean expected)
{
	gchar *journal_path = g_strconcat(path, ".sync", NULL);
	ConfigFile *file = xmms_cfg_open_file(journal_path);
	gboolean value = !expected;

	g_assert_nonnull(file);
	g_assert_true(xmms_cfg_read_boolean(file, "xmms", (gchar *) key,
					    &value));
	g_assert_cmpint(value, ==, expected);
	xmms_cfg_free(file);
	g_free(journal_path);
}

static GPtrArray *observer_conflicts;
static guint save_failure_notices;

static void save_failure_observer(gboolean failed, const gchar *error,
				  guint serial, gpointer data)
{
	(void) error;
	(void) serial;
	(void) data;
	if (failed)
		save_failure_notices++;
}

static void conflict_observer(const gchar *error, guint serial,
			      gpointer data)
{
	(void) serial;
	(void) data;
	if (error)
	{
		if (!observer_conflicts)
			observer_conflicts = g_ptr_array_new_with_free_func(
				g_free);
		g_ptr_array_add(observer_conflicts, g_strdup(error));
	}
}

static gboolean observer_saw_conflict(const gchar *needle)
{
	gboolean found = FALSE;
	guint i;

	for (i = 0; observer_conflicts && i < observer_conflicts->len; i++)
		if (strstr(g_ptr_array_index(observer_conflicts, i), needle))
			found = TRUE;
	return found;
}

static void clear_observer_conflicts(void)
{
	if (observer_conflicts)
		g_ptr_array_set_size(observer_conflicts, 0);
}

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

static void test_journal_write_failure_surfaced(void)
{
	gchar *dir = setup_profile("merge-journal-failure");
	gchar *path = profile_path(dir, "config");
	gchar *journal_path = g_strconcat(path, ".sync", NULL);
	gchar *error;

	write_text(path, initial_config);
	read_config();
	cfg.dim_titlebar = TRUE;
	g_assert_cmpint(g_mkdir(journal_path, 0700), ==, 0);
	save_config();
	g_assert_false(config_save_flush());
	error = config_save_shutdown_error();
	g_assert_nonnull(error);
	g_assert_nonnull(strstr(error, "journal"));
	g_free(error);
	g_assert_cmpint(g_rmdir(journal_path), ==, 0);
	g_assert_true(config_save_flush());
	assert_journal_bool(path, "dim_titlebar", TRUE);
	g_free(journal_path);
	g_free(path);
	teardown_profile(dir);
}

static void test_eq_migration_stale_snapshot(void)
{
	gchar *dir = setup_profile("eq-migration-stale");
	gchar *path = profile_path(dir, "config");
	gchar *backup = backup_path(path);
	gchar *legacy = g_strdup("[xmms]\nequalizer_preamp=10\n"
				 "equalizer_band0=-10\n");
	gchar *contents;
	ConfigEqSnapshot first, second, third;
	gfloat bands[CONFIG_EQ_BANDS] = { 0 };
	gfloat db = 0.0f;
	gfloat altered[CONFIG_EQ_BANDS] = { 0 };
	ConfigFile *file;

	write_text(path, legacy);
	g_assert_true(eq_gain_legacy_to_db(10.0, &db));
	config_eq_state_reset();
	config_eq_note_loaded(EQ_GAIN_FORMAT_ABSENT, db, bands);
	config_eq_snapshot_migration(&first, db, bands);
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	g_assert_true(config_eq_snapshot_apply(&first, path, TRUE, file));
	g_assert_true(eq_store_write_config_atomic(file, path, NULL));
	xmms_cfg_free(file);
	config_eq_snapshot_complete(&first, TRUE);
	config_eq_snapshot_clear(&first);

	config_eq_state_reset();
	config_eq_note_loaded(EQ_GAIN_FORMAT_ABSENT, db, bands);
	config_eq_snapshot_migration(&second, db, bands);
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	altered[0] = 2.5f;
	eq_store_write_gain(file, "xmms", "equalizer_preamp", 2.5f);
	eq_store_write_gain(file, "xmms", "equalizer_band0", altered[0]);
	g_assert_true(config_eq_snapshot_apply(&second, path, TRUE, file));
	g_assert_true(second.stale);
	g_assert_true(second.conflict);
	g_assert_true(eq_store_write_config_atomic(file, path, NULL));
	xmms_cfg_free(file);
	config_eq_snapshot_complete(&second, TRUE);
	config_eq_snapshot_clear(&second);

	config_eq_snapshot_prepare(&third, db, bands);
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	g_assert_true(config_eq_snapshot_apply(&third, path, TRUE, file));
	g_assert_false(third.conflict);
	g_assert_true(eq_store_write_config_atomic(file, path, NULL));
	xmms_cfg_free(file);
	config_eq_snapshot_complete(&third, TRUE);
	config_eq_snapshot_clear(&third);
	{
		ConfigFile *disk = xmms_cfg_open_file(path);
		gfloat preamp = 0.0f;

		g_assert_nonnull(disk);
		g_assert_true(xmms_cfg_read_float(disk, "xmms",
						  "equalizer_preamp", &preamp));
		g_assert_cmpfloat(preamp, ==, 2.5f);
		xmms_cfg_free(disk);
	}
	contents = read_text(backup);
	g_assert_cmpstr(contents, ==, legacy);
	g_free(contents);
	g_free(legacy);
	g_free(backup);
	g_free(path);
	teardown_profile(dir);
}

#endif
