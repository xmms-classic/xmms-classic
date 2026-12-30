/*
 * Shared configuration edit ordering recovery tests.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <string.h>

#include <glib/gstdio.h>

#include "xmms/config_order.h"
#include "xmms/config_save.h"
#include "xmms/main.h"
#include "xmms/main_internal.h"
#include "libxmms/configfile.h"
#include "eq-store-migration-support.h"
#include "test-config-sync-order-support.h"
#include "test-config-sync-conflict.h"

static void test_unchanged_peer_and_shutdown_keep_order(void)
{
	gchar *dir = setup_profile("order-no-fresh");
	gchar *path = profile_path(dir, "config");
	ConfigEditOrder *first;
	ConfigEditOrder *after;
	ConfigEditOrder *shutdown;
	ConfigEditOrder *peer;
	ConfigEditOrder *observed;
	guint64 peer_time;

	config_save_shutdown_cleanup();
	write_text(path, order_initial_config);
	read_config();
	cfg.snap_distance = 20;
	config_save_note_local("xmms", "snap_distance");
	save_config();
	g_assert_true(config_save_flush());
	first = order_journal_order(path, "xmms", "snap_distance");
	g_assert_nonnull(first);
	save_config();
	g_assert_true(config_save_flush());
	after = order_journal_order(path, "xmms", "snap_distance");
	g_assert_true(config_edit_order_equal(first, after));
	config_save_begin_shutdown();
	save_config();
	g_assert_true(config_save_flush());
	shutdown = order_journal_order(path, "xmms", "snap_distance");
	g_assert_true(config_edit_order_equal(first, shutdown));
	config_save_shutdown_cleanup();
	peer_time = config_edit_order_timestamp(first) + 1000;
	peer = config_edit_order_new(peer_time, "1");
	order_write_peer_state(path, 30, peer);
	read_config();
	cfg.snap_distance = 30;
	config_save_note_external("xmms", "snap_distance", "30");
	save_config();
	g_assert_true(config_save_flush());
	observed = order_journal_order(path, "xmms", "snap_distance");
	g_assert_true(config_edit_order_equal(peer, observed));
	config_edit_order_free(first);
	config_edit_order_free(after);
	config_edit_order_free(shutdown);
	config_edit_order_free(peer);
	config_edit_order_free(observed);
	config_save_shutdown_cleanup();
	g_free(path);
	teardown_profile(dir);
}

static void test_old_manual_and_external_recovery(void)
{
	gchar *dir = setup_profile("order-recovery");
	gchar *path = profile_path(dir, "config");
	ConfigFile *file;

	config_save_shutdown_cleanup();
	write_text(path, order_initial_config);
	read_config();
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	xmms_cfg_write_int(file, "xmms", "snap_distance", 25);
	g_assert_true(xmms_cfg_write_file(file, path));
	xmms_cfg_free(file);
	cfg.snap_distance = 40;
	config_sync_clear_captured_debug();
	save_config();
	g_assert_true(config_save_flush());
	g_assert_true(config_sync_saw_captured_debug(
		"Shared setting conflict for xmms.snap_distance"));
	g_assert_true(config_sync_saw_captured_debug("saved value 25"));
	order_assert_config_int(path, "snap_distance", 25);
	config_save_shutdown_cleanup();
	write_text(path, order_initial_config);
	read_config();
	cfg.snap_distance = 20;
	config_save_note_local("xmms", "snap_distance");
	save_config();
	g_assert_true(config_save_flush());
	order_assert_config_int(path, "snap_distance", 20);
	config_save_shutdown_cleanup();
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	xmms_cfg_write_int(file, "xmms", "snap_distance", 50);
	g_assert_true(xmms_cfg_write_file(file, path));
	xmms_cfg_free(file);
	read_config();
	g_assert_cmpuint(cfg.snap_distance, ==, 50);
	cfg.dim_titlebar = TRUE;
	config_save_note_local("xmms", "dim_titlebar");
	save_config();
	g_assert_true(config_save_flush());
	order_assert_config_int(path, "snap_distance", 50);
	cfg.snap_distance = 55;
	config_save_note_local("xmms", "snap_distance");
	save_config();
	g_assert_true(config_save_flush());
	order_assert_config_int(path, "snap_distance", 55);
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	xmms_cfg_write_string(file, "unrelated", "keep", "2");
	xmms_cfg_write_int(file, "unrelated", "extra", 7);
	g_assert_true(xmms_cfg_write_file(file, path));
	xmms_cfg_free(file);
	cfg.snap_distance = 33;
	config_save_note_local("xmms", "snap_distance");
	save_config();
	g_assert_true(config_save_flush());
	order_assert_config_int(path, "snap_distance", 33);
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	{
		gchar *keep = NULL;
		gint extra = 0;

		g_assert_true(xmms_cfg_read_string(file, "unrelated", "keep",
						   &keep));
		g_assert_cmpstr(keep, ==, "2");
		g_assert_true(xmms_cfg_read_int(file, "unrelated", "extra",
						&extra));
		g_assert_cmpint(extra, ==, 7);
		g_free(keep);
	}
	xmms_cfg_free(file);
	config_save_shutdown_cleanup();
	g_free(path);
	teardown_profile(dir);
}

static void run_tie_case(const gchar *local_session,
			 const gchar *saved_session,
			 const gchar *expected_value,
			 gboolean expect_conflict, gboolean expect_ordered)
{
	gchar *dir = g_dir_make_tmp("xmms-config-tie-XXXXXX", NULL);
	gchar *config_path = g_build_filename(dir, "config", NULL);
	gchar *journal_path = g_strconcat(config_path, ".sync", NULL);
	ConfigFile *merged = xmms_cfg_new();
	ConfigFile *journal = xmms_cfg_new();
	ConfigMergePlan *plan = g_new0(ConfigMergePlan, 1);
	ConfigMergeChange *change = g_new0(ConfigMergeChange, 1);
	ConfigMergeResult *result = NULL;
	GHashTable *orders = config_edit_order_table_new();
	ConfigEditOrder *saved_order = config_edit_order_new(1000,
							     saved_session);
	gchar *value = NULL;

	g_assert_nonnull(dir);
	xmms_cfg_write_string(merged, "xmms", "snap_distance", "20");
	xmms_cfg_write_string(journal, "xmms", "snap_distance", "20");
	config_edit_order_table_put_max(orders, "xmms", "snap_distance",
					saved_order);
	config_edit_order_journal_write(journal, orders);
	g_assert_true(xmms_cfg_write_file(journal, journal_path));
	plan->changes = g_ptr_array_new_with_free_func(config_merge_change_free);
	change->section = g_strdup("xmms");
	change->key = g_strdup("snap_distance");
	change->baseline = g_strdup("10");
	change->desired = g_strdup("30");
	change->dirty = TRUE;
	change->order = config_edit_order_new(1000, local_session);
	g_ptr_array_add(plan->changes, change);
	config_merge_plan_apply(plan, merged, config_path, &result);
	g_assert_true(xmms_cfg_read_string(merged, "xmms", "snap_distance",
					   &value));
	g_assert_cmpstr(value, ==, expected_value);
	g_assert_cmpuint(result->conflicts->len, ==, expect_conflict ? 1 : 0);
	if (expect_conflict)
		g_assert_cmpint(
			((ConfigMergeConflict *) g_ptr_array_index(
				result->conflicts, 0))->ordered,
			==, expect_ordered);
	g_free(value);
	config_merge_result_free(result);
	config_merge_plan_free(plan);
	xmms_cfg_free(merged);
	xmms_cfg_free(journal);
	config_edit_order_free(saved_order);
	g_hash_table_destroy(orders);
	g_remove(journal_path);
	g_free(journal_path);
	g_free(config_path);
	g_rmdir(dir);
	g_free(dir);
}

static void test_deterministic_tie_rule(void)
{
	run_tie_case("0", "1", "20", TRUE, TRUE);
	run_tie_case("1", "0", "30", FALSE, FALSE);
	run_tie_case("9", "9", "20", TRUE, TRUE);
}

void register_config_sync_order_recovery_tests(void);
void register_config_sync_order_recovery_tests(void)
{
	g_test_add_func("/config-sync/order-no-fresh-priority",
			test_unchanged_peer_and_shutdown_keep_order);
	g_test_add_func("/config-sync/order-recovery",
			test_old_manual_and_external_recovery);
	g_test_add_func("/config-sync/order-tie-rule",
			test_deterministic_tie_rule);
}
