/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <fcntl.h>
#include <string.h>
#include <sys/file.h>
#include <unistd.h>

#include <glib/gstdio.h>

#include "xmms/main.h"
#include "xmms/main_internal.h"
#include "xmms/config_eq.h"
#include "xmms/config_persist.h"
#include "xmms/eq_store_format.h"
#include "libxmms/configfile.h"
#include "test-config-sync-support.h"
#include "test-config-sync-conflict.h"

static GPtrArray *captured_debug;
G_LOCK_DEFINE_STATIC(captured_debug);

static void debug_capture_handler(const gchar *domain, GLogLevelFlags level,
				  const gchar *message, gpointer data)
{
	(void) domain;
	(void) data;
	if (!(level & G_LOG_LEVEL_DEBUG) || !message)
		return;
	G_LOCK(captured_debug);
	if (!captured_debug)
		captured_debug = g_ptr_array_new_with_free_func(g_free);
	g_ptr_array_add(captured_debug, g_strdup(message));
	G_UNLOCK(captured_debug);
}

gboolean config_sync_saw_captured_debug(const gchar *needle)
{
	gboolean found = FALSE;
	guint i;

	G_LOCK(captured_debug);
	for (i = 0; captured_debug && i < captured_debug->len; i++)
		if (strstr(g_ptr_array_index(captured_debug, i), needle))
			found = TRUE;
	G_UNLOCK(captured_debug);
	return found;
}

void config_sync_clear_captured_debug(void)
{
	G_LOCK(captured_debug);
	if (captured_debug)
		g_ptr_array_set_size(captured_debug, 0);
	G_UNLOCK(captured_debug);
}

void config_sync_debug_capture_init(void)
{
	g_log_set_handler(NULL, G_LOG_LEVEL_DEBUG, debug_capture_handler, NULL);
	captured_debug = g_ptr_array_new_with_free_func(g_free);
}

void config_sync_debug_capture_finish(void)
{
	if (captured_debug)
		g_ptr_array_free(captured_debug, TRUE);
	captured_debug = NULL;
}

typedef struct
{
	guint notices;
}
NoticeCount;

static void notice_count_handler(const gchar *domain, GLogLevelFlags level,
				 const gchar *message, gpointer data)
{
	NoticeCount *count = data;

	(void) domain;
	(void) level;
	(void) message;
	count->notices++;
}

static guint capture_notices(NoticeCount *count)
{
	return g_log_set_handler(NULL,
				 G_LOG_LEVEL_WARNING | G_LOG_LEVEL_MESSAGE |
					 G_LOG_LEVEL_INFO,
				 notice_count_handler, count);
}

static void test_same_key_conflict_keeps_saved(void)
{
	gchar *dir = setup_profile("merge-conflict");
	gchar *path = profile_path(dir, "config");
	NoticeCount notices = { 0 };
	guint notice_handler;

	write_text(path, initial_config);
	read_config();
	config_sync_clear_captured_debug();
	save_failure_notices = 0;
	config_save_set_observer(save_failure_observer, NULL);
	cfg.snap_distance = 40;
	set_int_value(path, "snap_distance", 25);
	notice_handler = capture_notices(&notices);
	save_config();
	g_assert_true(config_save_flush());
	g_log_remove_handler(NULL, notice_handler);
	g_assert_cmpuint(notices.notices, ==, 0);
	assert_config_int(path, "snap_distance", 25);
	g_assert_true(config_sync_saw_captured_debug(
		"Shared setting conflict for xmms.snap_distance"));
	g_assert_true(config_sync_saw_captured_debug("saved value 25"));
	g_assert_cmpuint(save_failure_notices, ==, 0);
	config_sync_clear_captured_debug();
	config_save_set_observer(NULL, NULL);

	save_config();
	g_assert_true(config_save_flush());
	assert_config_int(path, "snap_distance", 25);

	g_free(path);
	teardown_profile(dir);

	dir = setup_profile("merge-conflict-removed");
	path = profile_path(dir, "config");
	write_text(path, initial_config);
	read_config();
	cfg.snap_distance = 40;
	config_sync_clear_captured_debug();
	{
		ConfigFile *disk = xmms_cfg_open_file(path);

		g_assert_nonnull(disk);
		xmms_cfg_remove_key(disk, "xmms", "snap_distance");
		g_assert_true(xmms_cfg_write_file(disk, path));
		xmms_cfg_free(disk);
	}
	save_config();
	g_assert_true(config_save_flush());
	g_assert_true(config_sync_saw_captured_debug("saved value (removed)"));

	save_config();
	g_assert_true(config_save_flush());
	{
		ConfigFile *disk = xmms_cfg_open_file(path);
		gint value = 0;

		g_assert_nonnull(disk);
		g_assert_false(xmms_cfg_read_int(disk, "xmms",
						 "snap_distance", &value));
		xmms_cfg_free(disk);
	}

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
	config_sync_clear_captured_debug();
	save_config();
	set_int_value(path, "snap_distance", 25);
	close(lock_fd);
	g_assert_true(config_save_flush());
	g_assert_true(config_sync_saw_captured_debug(
		"Shared setting conflict for xmms.snap_distance"));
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
	config_sync_clear_captured_debug();
	g_assert_true(config_eq_snapshot_apply(&second, path, TRUE, file));
	g_assert_true(config_sync_saw_captured_debug("Equalizer gain conflict"));
	g_assert_true(second.conflict);
	g_assert_true(second.stale);
	config_eq_snapshot_complete(&second, TRUE);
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
	g_free(path);
	teardown_profile(dir);
}

static void test_eq_conflict_reconciles_live_and_no_replay(void)
{
	gchar *dir = setup_profile("eq-conflict-live");
	gchar *path = profile_path(dir, "config");
	ConfigFile *file;
	gint lock_fd;
	NoticeCount notices = { 0 };
	guint notice_handler;

	write_text(path, "[xmms]\nequalizer_gain_format=db-v1\n"
		   "equalizer_preamp=0\n"
		   "equalizer_band0=0\n"
		   "playlist_font=test-font\n"
		   "snap_distance=10\n"
		   "[coverviewerxp]\n"
		   "coverviewerxp_default_applied=TRUE\n");
	read_config();
	lock_fd = open(dir, O_RDONLY | O_CLOEXEC);
	g_assert_cmpint(lock_fd, >=, 0);
	{
		gint locked = flock(lock_fd, LOCK_EX);

		g_assert_cmpint(locked, ==, 0);
	}
	config_sync_clear_captured_debug();
	cfg.equalizer_preamp = 3.0f;
	cfg.equalizer_bands[0] = -2.0f;
	save_config();
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	eq_store_write_gain(file, "xmms", "equalizer_preamp", 5.0f);
	eq_store_write_gain(file, "xmms", "equalizer_band0", 1.5f);
	g_assert_true(eq_store_write_config_atomic(file, path, NULL));
	xmms_cfg_free(file);
	notice_handler = capture_notices(&notices);
	close(lock_fd);
	g_assert_true(config_save_flush());
	g_log_remove_handler(NULL, notice_handler);
	g_assert_cmpuint(notices.notices, ==, 0);
	g_assert_true(config_sync_saw_captured_debug("Equalizer gain conflict"));
	g_assert_cmpfloat(cfg.equalizer_preamp, ==, 5.0f);
	g_assert_cmpfloat(cfg.equalizer_bands[0], ==, 1.5f);

	g_free(cfg.playlist_font);
	cfg.playlist_font = g_strdup("later-font");
	save_config();
	g_assert_true(config_save_flush());
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	{
		gfloat preamp = 0.0f;
		gfloat band0 = 0.0f;

		g_assert_true(xmms_cfg_read_float(file, "xmms",
						  "equalizer_preamp", &preamp));
		g_assert_true(xmms_cfg_read_float(file, "xmms",
						  "equalizer_band0", &band0));
		g_assert_cmpfloat(preamp, ==, 5.0f);
		g_assert_cmpfloat(band0, ==, 1.5f);
	}
	xmms_cfg_free(file);
	assert_config_string(path, "playlist_font", "later-font");
	g_free(path);
	teardown_profile(dir);
}

void register_config_sync_conflict_tests(void)
{
	g_test_add_func("/config-sync/same-key-conflict",
			test_same_key_conflict_keeps_saved);
	g_test_add_func("/config-sync/stale-snapshot",
			test_stale_snapshot_detected);
	g_test_add_func("/config-sync/eq-curve-group",
			test_eq_curve_group_conflict);
	g_test_add_func("/config-sync/eq-conflict-live-reconcile",
			test_eq_conflict_reconciles_live_and_no_replay);
}
