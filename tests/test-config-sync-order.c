/*
 * Shared configuration edit ordering tests.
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

static void test_same_key_reversed_write_and_close(void)
{
	gchar *dir = setup_profile("order-reversed-close-a");
	gchar *path = profile_path(dir, "config");
	SyncChild a;
	SyncChild b;

	write_text(path, order_initial_config);
	a = order_spawn_child(0, FALSE, TRUE);
	b = order_spawn_child(1, FALSE, FALSE);
	order_child_edit_snap(&a, 20);
	order_child_edit_snap(&b, 30);
	order_child_save_blocked_start(&a);
	g_assert_cmpint(order_child_save_flush(&b), ==, 1);
	order_assert_config_int(path, "snap_distance", 30);
	order_child_release_blocked(&a);
	g_assert_cmpint(order_child_flush_result(&a), ==, 1);
	order_assert_config_int(path, "snap_distance", 30);
	g_assert_cmpint(order_child_save_flush(&a), ==, 1);
	order_assert_config_int(path, "snap_distance", 30);
	g_assert_cmpint(order_child_save_flush(&b), ==, 1);
	order_assert_config_int(path, "snap_distance", 30);
	order_child_close(&a);
	order_child_close(&b);
	g_free(path);
	teardown_profile(dir);

	dir = setup_profile("order-reversed-close-b");
	path = profile_path(dir, "config");
	write_text(path, order_initial_config);
	a = order_spawn_child(0, FALSE, FALSE);
	b = order_spawn_child(1, FALSE, FALSE);
	order_child_edit_snap(&a, 20);
	order_child_edit_snap(&b, 30);
	g_assert_cmpint(order_child_save_flush(&a), ==, 1);
	order_assert_config_int(path, "snap_distance", 20);
	g_assert_cmpint(order_child_save_flush(&b), ==, 1);
	order_assert_config_int(path, "snap_distance", 30);
	g_assert_cmpint(order_child_save_flush(&b), ==, 1);
	order_assert_config_int(path, "snap_distance", 30);
	g_assert_cmpint(order_child_save_flush(&a), ==, 1);
	order_assert_config_int(path, "snap_distance", 30);
	order_child_close(&a);
	order_child_close(&b);
	g_free(path);
	teardown_profile(dir);
}

static void test_retry_after_failure_keeps_latest(void)
{
	gchar *dir = setup_profile("order-retry");
	gchar *path = profile_path(dir, "config");
	SyncChild a;
	SyncChild b;

	write_text(path, order_initial_config);
	a = order_spawn_child(0, TRUE, FALSE);
	b = order_spawn_child(1, FALSE, FALSE);
	order_child_edit_snap(&a, 20);
	order_child_edit_snap(&b, 30);
	g_assert_cmpint(order_child_save_flush(&a), ==, 0);
	order_assert_config_int(path, "snap_distance", 10);
	g_assert_cmpint(order_child_save_flush(&b), ==, 1);
	order_assert_config_int(path, "snap_distance", 30);
	g_assert_cmpint(order_child_retry_flush(&a), ==, 1);
	order_assert_config_int(path, "snap_distance", 30);
	g_assert_cmpint(order_child_save_flush(&a), ==, 1);
	order_assert_config_int(path, "snap_distance", 30);
	order_child_close(&a);
	order_child_close(&b);
	g_free(path);
	teardown_profile(dir);
}

static void test_independent_and_per_session_edits(void)
{
	gchar *dir = setup_profile("order-independent");
	gchar *path = profile_path(dir, "config");
	SyncChild a;
	SyncChild b;
	ConfigFile *file;

	write_text(path, order_initial_config);
	a = order_spawn_child(0, FALSE, FALSE);
	b = order_spawn_child(1, FALSE, FALSE);
	order_child_edit_snap(&a, 20);
	order_child_edit_dim(&b, TRUE);
	g_assert_cmpint(order_child_save_flush(&b), ==, 1);
	g_assert_cmpint(order_child_save_flush(&a), ==, 1);
	order_assert_config_int(path, "snap_distance", 20);
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	{
		gboolean dim = FALSE;
		gint session_x = 0;
		gint keep = 0;

		g_assert_true(xmms_cfg_read_boolean(file, "xmms",
						    "dim_titlebar", &dim));
		g_assert_true(dim);
		g_assert_true(xmms_cfg_read_int(file, "xmms.session.1",
						"player_x", &session_x));
		g_assert_cmpint(session_x, ==, 650);
		g_assert_true(xmms_cfg_read_int(file, "unrelated", "keep",
						&keep));
		g_assert_cmpint(keep, ==, 1);
	}
	xmms_cfg_free(file);
	order_child_close(&a);
	order_child_close(&b);
	g_free(path);
	teardown_profile(dir);
}

static void test_removal_return_and_coalesced(void)
{
	gchar *dir = setup_profile("order-removal");
	gchar *path = profile_path(dir, "config");
	ConfigEditOrder *first;
	ConfigEditOrder *second;
	ConfigEditOrder *third;
	ConfigEditOrder *removed;
	ConfigEditOrder *returned;
	gint lock_fd;

	config_save_shutdown_cleanup();
	write_text(path, order_initial_config);
	read_config();
	playlist_font_scale_from_config = TRUE;
	cfg.playlist_font_scale = 3;
	config_save_note_local("xmms", "playlist_font_scale");
	save_config();
	g_assert_true(config_save_flush());
	first = order_journal_order(path, "xmms", "playlist_font_scale");
	g_assert_nonnull(first);
	cfg.playlist_font_scale = 5;
	config_save_note_local("xmms", "playlist_font_scale");
	save_config();
	g_assert_true(config_save_flush());
	second = order_journal_order(path, "xmms", "playlist_font_scale");
	g_assert_cmpint(config_edit_order_compare(second, first), >, 0);
	cfg.playlist_font_scale = 3;
	config_save_note_local("xmms", "playlist_font_scale");
	save_config();
	g_assert_true(config_save_flush());
	order_assert_config_int(path, "playlist_font_scale", 3);
	third = order_journal_order(path, "xmms", "playlist_font_scale");
	g_assert_cmpint(config_edit_order_compare(third, second), >, 0);
	playlist_font_scale_from_config = FALSE;
	config_save_note_local("xmms", "playlist_font_scale");
	save_config();
	g_assert_true(config_save_flush());
	{
		ConfigFile *file = xmms_cfg_open_file(path);
		gint value = 0;

		g_assert_nonnull(file);
		g_assert_false(xmms_cfg_read_int(file, "xmms",
						 "playlist_font_scale", &value));
		xmms_cfg_free(file);
	}
	removed = order_journal_order(path, "xmms", "playlist_font_scale");
	g_assert_nonnull(removed);
	g_assert_cmpint(config_edit_order_compare(removed, third), >, 0);
	playlist_font_scale_from_config = TRUE;
	cfg.playlist_font_scale = 3;
	config_save_note_local("xmms", "playlist_font_scale");
	save_config();
	g_assert_true(config_save_flush());
	order_assert_config_int(path, "playlist_font_scale", 3);
	returned = order_journal_order(path, "xmms", "playlist_font_scale");
	g_assert_cmpint(config_edit_order_compare(returned, removed), >, 0);
	lock_fd = order_lock_dir(dir);
	cfg.snap_distance = 20;
	config_save_note_local("xmms", "snap_distance");
	save_config();
	cfg.snap_distance = 30;
	config_save_note_local("xmms", "snap_distance");
	save_config();
	close(lock_fd);
	g_assert_true(config_save_flush());
	order_assert_config_int(path, "snap_distance", 30);
	config_edit_order_free(first);
	config_edit_order_free(second);
	config_edit_order_free(third);
	config_edit_order_free(removed);
	config_edit_order_free(returned);
	config_save_shutdown_cleanup();
	g_free(path);
	teardown_profile(dir);
}


static const gchar scale_order_config[] =
	"[xmms]\n"
	"equalizer_gain_format=db-v1\n"
	"equalizer_preamp=0\n"
	"skin_autoscale=FALSE\n"
	"skin_scale=1.0\n"
	"skin_enlarge=FALSE\n"
	"doublesize=FALSE\n"
	"window_scale=1\n"
	"save_window_positions=TRUE\n"
	"player_x=40\nplayer_y=50\n"
	"equalizer_x=40\nequalizer_y=166\n"
	"playlist_x=40\nplaylist_y=282\n"
	"[coverviewerxp]\n"
	"coverviewerxp_default_applied=TRUE\n";

static const gchar scale_order_config_missing_legacy[] =
	"[xmms]\n"
	"equalizer_gain_format=db-v1\n"
	"equalizer_preamp=0\n"
	"skin_autoscale=TRUE\n"
	"skin_scale=0\n"
	"skin_enlarge=FALSE\n"
	"save_window_positions=TRUE\n"
	"player_x=40\nplayer_y=50\n"
	"equalizer_x=40\nequalizer_y=166\n"
	"playlist_x=40\nplaylist_y=282\n"
	"[coverviewerxp]\n"
	"coverviewerxp_default_applied=TRUE\n";

static void set_legacy_scale_values(const gchar *path, gboolean doublesize,
				    gint window_scale)
{
	ConfigFile *file = xmms_cfg_open_file((gchar *) path);

	g_assert_nonnull(file);
	xmms_cfg_write_boolean(file, "xmms", "doublesize", doublesize);
	xmms_cfg_write_int(file, "xmms", "window_scale", window_scale);
	g_assert_true(xmms_cfg_write_file(file, (gchar *) path));
	xmms_cfg_free(file);
}

static void test_deliberate_enlarge_order_both_exit_orders(void)
{
	gchar *dir = setup_profile("order-enlarge-a");
	gchar *path = profile_path(dir, "config");
	SyncChild a;
	SyncChild b;

	write_text(path, scale_order_config);
	a = order_spawn_child(0, FALSE, FALSE);
	b = order_spawn_child(1, FALSE, FALSE);
	order_child_edit_enlarge(&a, TRUE);
	order_child_sync_enlarge(&b, TRUE);
	order_child_edit_enlarge(&b, FALSE);
	g_assert_cmpint(order_child_save_flush(&b), ==, 1);
	g_assert_cmpint(order_child_save_flush(&a), ==, 1);
	g_assert_cmpint(order_child_save_flush(&a), ==, 1);
	{
		ConfigFile *file = xmms_cfg_open_file(path);
		gboolean enlarged = TRUE;

		g_assert_nonnull(file);
		g_assert_true(xmms_cfg_read_boolean(file, "xmms",
						    "skin_enlarge",
						    &enlarged));
		g_assert_false(enlarged);
		xmms_cfg_free(file);
	}
	order_child_close(&a);
	order_child_close(&b);
	g_free(path);
	teardown_profile(dir);

	dir = setup_profile("order-enlarge-b");
	path = profile_path(dir, "config");
	write_text(path, scale_order_config);
	a = order_spawn_child(0, FALSE, FALSE);
	b = order_spawn_child(1, FALSE, FALSE);
	order_child_edit_enlarge(&a, TRUE);
	order_child_sync_enlarge(&b, TRUE);
	order_child_edit_enlarge(&b, FALSE);
	g_assert_cmpint(order_child_save_flush(&a), ==, 1);
	g_assert_cmpint(order_child_save_flush(&b), ==, 1);
	g_assert_cmpint(order_child_save_flush(&a), ==, 1);
	{
		ConfigFile *file = xmms_cfg_open_file(path);
		gboolean enlarged = TRUE;

		g_assert_nonnull(file);
		g_assert_true(xmms_cfg_read_boolean(file, "xmms",
						    "skin_enlarge",
						    &enlarged));
		g_assert_false(enlarged);
		xmms_cfg_free(file);
	}
	order_child_close(&a);
	order_child_close(&b);
	g_free(path);
	teardown_profile(dir);
}

static void test_automatic_scale_never_claims_priority(void)
{
	gchar *dir = setup_profile("order-auto-scale");
	gchar *path = profile_path(dir, "config");
	ConfigFile *file;

	config_save_shutdown_cleanup();
	write_text(path, scale_order_config);
	read_config();
	config_sync_clear_captured_debug();
	cfg.skin_baseline_scale = 2;
	cfg.doublesize = 1;
	save_config();
	g_assert_true(config_save_flush());
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	{
		gboolean doublesize = FALSE;
		gint window_scale = 0;

		g_assert_true(xmms_cfg_read_boolean(file, "xmms",
						    "doublesize", &doublesize));
		g_assert_true(doublesize);
		g_assert_true(xmms_cfg_read_int(file, "xmms", "window_scale",
						&window_scale));
		g_assert_cmpint(window_scale, ==, 2);
	}
	xmms_cfg_free(file);
	g_assert_null(order_journal_order(path, "xmms", "doublesize"));
	g_assert_null(order_journal_order(path, "xmms", "window_scale"));
	g_assert_false(config_sync_saw_captured_debug(
		"Shared setting conflict for xmms."));
	g_free(path);
	teardown_profile(dir);

	dir = setup_profile("order-auto-scale-current");
	path = profile_path(dir, "config");
	write_text(path, scale_order_config);
	read_config();
	config_sync_clear_captured_debug();
	set_legacy_scale_values(path, TRUE, 2);
	cfg.skin_baseline_scale = 2;
	cfg.doublesize = 1;
	save_config();
	g_assert_true(config_save_flush());
	g_assert_null(order_journal_order(path, "xmms", "doublesize"));
	g_assert_null(order_journal_order(path, "xmms", "window_scale"));
	g_assert_false(config_sync_saw_captured_debug(
		"Shared setting conflict for xmms."));
	g_free(path);
	teardown_profile(dir);

	dir = setup_profile("order-auto-scale-missing");
	path = profile_path(dir, "config");
	write_text(path, scale_order_config_missing_legacy);
	read_config();
	config_sync_clear_captured_debug();
	set_legacy_scale_values(path, FALSE, 1);
	cfg.skin_baseline_scale = 2;
	cfg.doublesize = 1;
	save_config();
	g_assert_true(config_save_flush());
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	{
		gboolean doublesize = FALSE;
		gint window_scale = 0;

		g_assert_true(xmms_cfg_read_boolean(file, "xmms",
						    "doublesize", &doublesize));
		g_assert_true(doublesize);
		g_assert_true(xmms_cfg_read_int(file, "xmms", "window_scale",
						&window_scale));
		g_assert_cmpint(window_scale, ==, 2);
	}
	xmms_cfg_free(file);
	g_assert_null(order_journal_order(path, "xmms", "doublesize"));
	g_assert_null(order_journal_order(path, "xmms", "window_scale"));
	g_assert_false(config_sync_saw_captured_debug(
		"Shared setting conflict for xmms."));
	config_save_shutdown_cleanup();
	g_free(path);
	teardown_profile(dir);
}

void register_config_sync_order_tests(void);
void register_config_sync_order_tests(void)
{
	g_test_add_func("/config-sync/order-same-key-orders",
			test_same_key_reversed_write_and_close);
	g_test_add_func("/config-sync/order-retry-failure",
			test_retry_after_failure_keeps_latest);
	g_test_add_func("/config-sync/order-independent-session",
			test_independent_and_per_session_edits);
	g_test_add_func("/config-sync/order-removal-return-coalesce",
			test_removal_return_and_coalesced);
	g_test_add_func("/config-sync/order-enlarge-both-exit-orders",
			test_deliberate_enlarge_order_both_exit_orders);
	g_test_add_func("/config-sync/order-auto-scale-no-priority",
			test_automatic_scale_never_claims_priority);
}
