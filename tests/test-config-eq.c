/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <string.h>

#include <glib.h>
#include <glib/gstdio.h>

#include "xmms/config_persist.h"
#include "xmms/config_eq.h"
#include "xmms/eq_gain.h"
#include "xmms/eq_store_format.h"

#include "config-persist-test-support.h"

static gfloat config_preamp(const gchar *path)
{
	ConfigFile *file = xmms_cfg_open_file((gchar *) path);
	gfloat value = 0.0f;
	gboolean ok;

	g_assert_nonnull(file);
	ok = xmms_cfg_read_float(file, "xmms", "equalizer_preamp", &value);
	g_assert_true(ok);
	xmms_cfg_free(file);
	return value;
}

static void test_config_eq_non_editing_preserves_newer(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	gfloat bands[CONFIG_EQ_BANDS] = { 0 };
	gfloat value = 5.0f;
	ConfigFile *file;
	ConfigEqSnapshot snap;
	guint i;
	gboolean ok;

	ok = g_file_set_contents(target,
				 "[xmms]\n"
				 "equalizer_gain_format=db-v1\n"
				 "equalizer_preamp=0\n", -1, NULL);
	g_assert_true(ok);
	config_eq_state_reset();
	config_eq_note_loaded(EQ_GAIN_FORMAT_DB_V1, 0.0f, bands);
	file = xmms_cfg_open_file(target);
	g_assert_nonnull(file);
	eq_store_write_gain(file, "xmms", "equalizer_preamp", value);
	ok = eq_store_write_config_atomic(file, target, NULL);
	g_assert_true(ok);
	xmms_cfg_free(file);
	for (i = 0; i < 2; i++)
	{
		file = xmms_cfg_open_file(target);
		g_assert_nonnull(file);
		config_eq_snapshot_prepare(&snap, 0.0f, bands);
		g_assert_true(config_eq_snapshot_apply(&snap, target,
						      TRUE, file));
		ok = eq_store_write_config_atomic(file, target, NULL);
		g_assert_true(ok);
		xmms_cfg_free(file);
		config_eq_snapshot_complete(&snap, TRUE);
		config_eq_snapshot_clear(&snap);
		g_assert_cmpfloat(config_preamp(target), ==, value);
	}
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

static void test_config_eq_conflict_keeps_saved_curve(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	gfloat bands[CONFIG_EQ_BANDS] = { 0 };
	ConfigFile *file;
	ConfigEqSnapshot snap;
	gboolean ok;

	ok = g_file_set_contents(target,
				 "[xmms]\n"
				 "equalizer_gain_format=db-v1\n"
				 "equalizer_preamp=0\n", -1, NULL);
	g_assert_true(ok);
	config_eq_state_reset();
	config_eq_note_loaded(EQ_GAIN_FORMAT_DB_V1, 0.0f, bands);
	file = xmms_cfg_open_file(target);
	g_assert_nonnull(file);
	eq_store_write_gain(file, "xmms", "equalizer_preamp", 5.0f);
	ok = eq_store_write_config_atomic(file, target, NULL);
	g_assert_true(ok);
	xmms_cfg_free(file);
	file = xmms_cfg_open_file(target);
	g_assert_nonnull(file);
	config_eq_snapshot_prepare(&snap, 3.0f, bands);
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*Equalizer gain conflict*");
	g_assert_true(config_eq_snapshot_apply(&snap, target, TRUE, file));
	g_test_assert_expected_messages();
	g_assert_cmpfloat(config_preamp(target), ==, 5.0f);
	config_eq_snapshot_clear(&snap);
	xmms_cfg_free(file);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

static void test_lock_target_failure_reported(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "missing", "config", NULL);
	SerializeTracker tracker;
	ConfigPersistWriter *writer;
	gchar *error;

	tracker_init(&tracker);
	writer = config_persist_writer_new(config_persist_default_file_ops(),
					   NULL, test_serialize,
					   test_free_snapshot);
	config_persist_writer_submit(writer, target,
				     snapshot_new(&tracker, "next\n"));
	g_assert_false(config_persist_writer_flush(writer));
	error = config_persist_writer_dup_error(writer);
	g_assert_nonnull(error);
	g_assert_nonnull(strstr(error, "lock-target:"));
	{
		gboolean exists = g_file_test(target, G_FILE_TEST_EXISTS);

		g_assert_false(exists);
	}
	g_free(error);
	config_persist_writer_free(writer);
	tracker_clear(&tracker);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/config-eq/non-editing-preserves-newer",
			test_config_eq_non_editing_preserves_newer);
	g_test_add_func("/config-eq/conflict-keeps-saved-curve",
			test_config_eq_conflict_keeps_saved_curve);
	g_test_add_func("/config-eq/lock-target-failure",
			test_lock_target_failure_reported);
	return g_test_run();
}
