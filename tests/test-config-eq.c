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
#include "xmms/config_order.h"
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
	g_assert_true(config_eq_snapshot_apply(&snap, target, TRUE, file));
	g_assert_cmpfloat(config_preamp(target), ==, 5.0f);
	config_eq_snapshot_clear(&snap);
	xmms_cfg_free(file);
	g_free(target);
	remove_tree(dir);
	g_free(dir);
}

static void write_curve_journal(const gchar *target, gfloat preamp,
				const ConfigEditOrder *order)
{
	gchar *journal_path = g_strconcat(target, ".sync", NULL);
	ConfigFile *journal = xmms_cfg_new();
	GHashTable *orders = config_edit_order_table_new();

	xmms_cfg_write_string(journal, "xmms", EQ_GAIN_FORMAT_CONFIG_KEY,
			      EQ_GAIN_FORMAT_DB_V1_VALUE);
	eq_store_write_gain(journal, "xmms", "equalizer_preamp", preamp);
	config_eq_curve_record_order(orders, order);
	config_edit_order_journal_write(journal, orders);
	g_assert_true(xmms_cfg_write_file(journal, journal_path));
	g_hash_table_destroy(orders);
	xmms_cfg_free(journal);
	g_free(journal_path);
}

static void test_config_eq_ordered_curve(void)
{
	gchar *dir = make_dir();
	gchar *target = g_build_filename(dir, "config", NULL);
	gfloat bands[CONFIG_EQ_BANDS] = { 0 };
	ConfigEditOrder *saved = config_edit_order_new(2000, "1");
	ConfigEditOrder *older = config_edit_order_new(1000, "2");
	ConfigEditOrder *newer = config_edit_order_new(3000, "3");
	ConfigFile *file;
	ConfigEqSnapshot snap;

	{
		gboolean written = g_file_set_contents(
			target, "[xmms]\n"
			"equalizer_gain_format=db-v1\n"
			"equalizer_preamp=5\n", -1, NULL);

		g_assert_true(written);
	}
	config_eq_state_reset();
	config_eq_note_loaded(EQ_GAIN_FORMAT_DB_V1, 0.0f, bands);
	write_curve_journal(target, 5.0f, saved);

	file = xmms_cfg_open_file(target);
	g_assert_nonnull(file);
	config_eq_snapshot_prepare(&snap, 3.0f, bands);
	snap.order = config_edit_order_copy(older);
	g_assert_true(config_eq_snapshot_apply(&snap, target, TRUE, file));
	g_assert_true(snap.conflict);
	g_assert_true(snap.stale);
	g_assert_null(snap.accepted_order);
	g_assert_cmpfloat(config_preamp(target), ==, 5.0f);
	config_eq_snapshot_clear(&snap);
	xmms_cfg_free(file);

	file = xmms_cfg_open_file(target);
	g_assert_nonnull(file);
	config_eq_snapshot_prepare(&snap, 3.0f, bands);
	snap.order = config_edit_order_copy(newer);
	g_assert_true(config_eq_snapshot_apply(&snap, target, TRUE, file));
	g_assert_false(snap.conflict);
	g_assert_nonnull(snap.accepted_order);
	g_assert_cmpint(config_edit_order_compare(snap.accepted_order, newer),
			==, 0);
	g_assert_true(eq_store_write_config_atomic(file, target, NULL));
	xmms_cfg_free(file);
	config_eq_snapshot_complete(&snap, TRUE);
	config_eq_snapshot_clear(&snap);
	g_assert_cmpfloat(config_preamp(target), ==, 3.0f);
	{
		ConfigFile *disk = xmms_cfg_open_file(target);
		gchar *marker = NULL;
		gfloat band = 1.0f;

		g_assert_nonnull(disk);
		g_assert_true(xmms_cfg_read_string(disk, "xmms",
						   EQ_GAIN_FORMAT_CONFIG_KEY,
						   &marker));
		g_assert_cmpstr(marker, ==, EQ_GAIN_FORMAT_DB_V1_VALUE);
		g_free(marker);
		g_assert_true(xmms_cfg_read_float(disk, "xmms",
						  "equalizer_band9", &band));
		g_assert_cmpfloat(band, ==, 0.0f);
		xmms_cfg_free(disk);
	}
	config_edit_order_free(saved);
	config_edit_order_free(older);
	config_edit_order_free(newer);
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
	g_test_add_func("/config-eq/ordered-curve",
			test_config_eq_ordered_curve);
	g_test_add_func("/config-eq/lock-target-failure",
			test_lock_target_failure_reported);
	return g_test_run();
}
