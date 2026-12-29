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

#include "xmms/eq_gain.h"
#include "xmms/eq_presets.h"
#include "xmms/eq_store_format.h"
#include "xmms/config_persist.h"
#include "libxmms/xmms_paths.h"
#include "eq-store-migration-support.h"

static const gchar legacy_preset[] =
	"[Presets]\n"
	"Preset0=Custom\n"
	"\n"
	"[Custom]\n"
	"Group=Custom\n"
	"Preamp=10\n"
	"Band0=-10\n"
	"\n";

void test_preset_migration_restart_and_backup(void)
{
	gchar *dir = setup_profile("preset-legacy");
	gchar *path = profile_path(dir, "eq.preset");
	gchar *backup = backup_path(path);
	gchar *content;
	EqPresetStore *store;
	EqPreset *preset;
	gfloat expected_pre = 0.0f, expected_band = 0.0f;

	g_assert_true(eq_gain_legacy_to_db(10.0, &expected_pre));
	g_assert_true(eq_gain_legacy_to_db(-10.0, &expected_band));
	write_text(path, legacy_preset);
	store = eqp_store_new();
	eqp_store_load(store);
	g_assert_true(eqp_store_flush(store));
	preset = eqp_store_find(store, FALSE, "Custom");
	g_assert_nonnull(preset);
	g_assert_cmpfloat_with_epsilon(preset->preamp, expected_pre, 1e-5f);
	g_assert_cmpfloat_with_epsilon(preset->bands[0], expected_band,
				       1e-5f);
	g_assert_cmpfloat(preset->bands[1], ==, 0.0f);
	content = read_text(path);
	g_assert_nonnull(strstr(content, "GainFormat=db-v1"));
	g_assert_nonnull(strstr(content, "Grouped=1"));
	g_free(content);
	content = read_text(backup);
	g_assert_cmpstr(content, ==, legacy_preset);
	g_free(content);
	eqp_store_free(store);

	write_text(backup, "ORIGINAL-SENTINEL");
	store = eqp_store_new();
	eqp_store_load(store);
	g_assert_true(eqp_store_flush(store));
	preset = eqp_store_find(store, FALSE, "Custom");
	g_assert_nonnull(preset);
	g_assert_cmpfloat_with_epsilon(preset->preamp, expected_pre, 1e-5f);
	eqp_store_free(store);
	content = read_text(backup);
	g_assert_cmpstr(content, ==, "ORIGINAL-SENTINEL");
	g_free(content);
	g_free(backup);
	g_free(path);
	teardown_profile(dir);
}

static const gchar newer_preset[] =
	"[Presets]\n"
	"Preset0=Newer\n"
	"Grouped=1\n"
	"GainFormat=db-v1\n"
	"\n"
	"[Newer]\n"
	"Preamp=2\n"
	"Group=Custom\n"
	"Band0=3\n"
	"\n";

void test_preset_concurrent_migration_preserves_newer(void)
{
	gchar *dir = setup_profile("preset-concurrent");
	gchar *path = profile_path(dir, "eq.preset");
	gchar *backup = backup_path(path);
	gchar *content, *xmms_dir;
	EqPresetStore *store;
	EqPreset *preset;
	gint lock_fd, lock_rc, close_rc;

	write_text(path, legacy_preset);
	xmms_dir = xmms_user_dir();
	lock_fd = open(xmms_dir, O_RDONLY | O_CLOEXEC);
	if (lock_fd < 0)
		g_error("unable to open profile directory");
	lock_rc = flock(lock_fd, LOCK_EX);
	if (lock_rc != 0)
		g_error("unable to lock profile directory");
	g_free(xmms_dir);
	store = eqp_store_new();
	eqp_store_load(store);
	write_text(backup, legacy_preset);
	write_text(path, newer_preset);
	close_rc = close(lock_fd);
	if (close_rc != 0)
		g_error("unable to close profile directory");
	g_assert_true(eqp_store_flush(store));
	content = read_text(path);
	g_assert_cmpstr(content, ==, newer_preset);
	g_free(content);
	content = read_text(backup);
	g_assert_cmpstr(content, ==, legacy_preset);
	g_free(content);
	eqp_store_free(store);

	store = eqp_store_new();
	eqp_store_load(store);
	preset = eqp_store_find(store, FALSE, "Newer");
	g_assert_nonnull(preset);
	g_assert_cmpfloat(preset->preamp, ==, 2.0f);
	g_assert_cmpfloat(preset->bands[0], ==, 3.0f);
	eqp_store_free(store);
	g_free(backup);
	g_free(path);
	teardown_profile(dir);
}

void test_preset_interrupted_save_recovers(void)
{
	gchar *dir = setup_profile("preset-interrupted");
	gchar *path = profile_path(dir, "eq.preset");
	gchar *backup = backup_path(path);
	gchar *content;
	EqPresetStore *store;
	EqPreset *preset;
	gfloat expected_pre = 0.0f, fresh[EQP_BANDS];

	g_assert_true(eq_gain_legacy_to_db(10.0, &expected_pre));
	memset(fresh, 0, sizeof (fresh));
	fresh[0] = 1.5f;
	write_text(path, legacy_preset);
	g_assert_cmpint(g_mkdir(backup, 0700), ==, 0);
	store = eqp_store_new();
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*Failed to save equalizer preset store*");
	eqp_store_load(store);
	g_assert_false(eqp_store_flush(store));
	g_test_assert_expected_messages();
	content = read_text(path);
	g_assert_cmpstr(content, ==, legacy_preset);
	g_free(content);
	preset = eqp_store_find(store, FALSE, "Custom");
	g_assert_nonnull(preset);
	g_assert_cmpfloat_with_epsilon(preset->preamp, expected_pre, 1e-5f);
	eqp_store_save(store, FALSE, "Fresh", 1.5f, fresh);
	g_assert_false(eqp_store_flush(store));
	g_assert_cmpint(g_rmdir(backup), ==, 0);
	g_assert_true(eqp_store_flush(store));
	preset = eqp_store_find(store, FALSE, "Fresh");
	g_assert_nonnull(preset);
	g_assert_cmpfloat(preset->preamp, ==, 1.5f);
	content = read_text(path);
	g_assert_nonnull(strstr(content, "Preset1=Fresh"));
	g_assert_nonnull(strstr(content, "GainFormat=db-v1"));
	g_free(content);
	content = read_text(backup);
	g_assert_cmpstr(content, ==, legacy_preset);
	g_free(content);
	eqp_store_free(store);
	g_free(backup);
	g_free(path);
	teardown_profile(dir);
}

void test_external_preset_changes_only_on_save(void)
{
	gchar *dir = setup_profile("preset-external");
	gchar *path = profile_path(dir, "legacy.preset");
	gchar *content;
	gfloat preamp = 0.0f, bands[EQP_BANDS], expected = 0.0f;
	gint i;

	write_text(path, "[Equalizer preset]\nPreamp=10\nBand0=-10\n");
	for (i = 0; i < EQP_BANDS; i++)
		bands[i] = 0.0f;
	g_assert_true(eq_gain_legacy_to_db(10.0, &expected));
	g_assert_true(eqp_read_xmms_preset_file(path, &preamp, bands));
	g_assert_cmpfloat_with_epsilon(preamp, expected, 1e-5f);
	g_assert_cmpfloat_with_epsilon(bands[0], -expected, 1e-5f);
	content = read_text(path);
	g_assert_cmpstr(content, ==,
			"[Equalizer preset]\nPreamp=10\nBand0=-10\n");
	g_free(content);
	g_assert_true(eqp_write_xmms_preset(path, preamp, bands));
	content = read_text(path);
	g_assert_nonnull(strstr(content, "GainFormat=db-v1"));
	g_free(content);
	g_free(path);
	teardown_profile(dir);
}

void test_preset_gap_recovers_and_blocks_auto_migration(void)
{
	gchar *dir = setup_profile("preset-gap");
	gchar *path = profile_path(dir, "eq.preset");
	gchar *backup = backup_path(path);
	gchar *content;
	EqPresetStore *store;
	EqPreset *preset;
	gfloat expected = 0.0f, bands[EQP_BANDS] = { 0 };
	const gchar *original = "[Presets]\n"
		"Preset0=First\n"
		"Preset2=Later\n"
		"\n"
		"[First]\nPreamp=10\n\n"
		"[Later]\nBand0=-10\n";

	g_assert_true(eq_gain_legacy_to_db(10.0, &expected));
	write_text(path, original);
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*missing Preset1*");
	store = eqp_store_new();
	eqp_store_load(store);
	g_test_assert_expected_messages();
	g_assert_true(eqp_store_flush(store));
	preset = eqp_store_find(store, FALSE, "First");
	g_assert_nonnull(preset);
	g_assert_cmpfloat_with_epsilon(preset->preamp, expected, 1e-5f);
	preset = eqp_store_find(store, FALSE, "Later");
	g_assert_nonnull(preset);
	g_assert_cmpfloat_with_epsilon(preset->bands[0], -expected, 1e-5f);
	content = read_text(path);
	g_assert_cmpstr(content, ==, original);
	g_free(content);
	{
		gboolean exists = g_file_test(backup, G_FILE_TEST_EXISTS);

		g_assert_false(exists);
	}
	eqp_store_save(store, FALSE, "New", 1.5f, bands);
	g_assert_true(eqp_store_flush(store));
	preset = eqp_store_find(store, FALSE, "New");
	g_assert_nonnull(preset);
	g_assert_cmpfloat(preset->preamp, ==, 1.5f);
	content = read_text(path);
	g_assert_nonnull(strstr(content, "GainFormat=db-v1"));
	g_assert_nonnull(strstr(content, "Preset2=New"));
	g_free(content);
	content = read_text(backup);
	g_assert_cmpstr(content, ==, original);
	g_free(content);
	eqp_store_free(store);
	g_free(backup);
	g_free(path);
	teardown_profile(dir);
}

typedef enum
{
	RENAME_HOOK_PASS,
	RENAME_HOOK_BLOCK,
	RENAME_HOOK_FAIL
}
RenameHookMode;

static GMutex rename_hook_lock;
static GCond rename_hook_cond;
static RenameHookMode rename_hook_mode;
static gboolean rename_hook_entered;
static gboolean rename_hook_release;

static gboolean rename_hook(const gchar *phase, const gchar *filename)
{
	if (strcmp(phase, "rename") != 0 ||
	    !g_str_has_suffix(filename, "/eq.preset"))
		return TRUE;
	g_mutex_lock(&rename_hook_lock);
	if (rename_hook_mode == RENAME_HOOK_BLOCK)
	{
		rename_hook_entered = TRUE;
		g_cond_broadcast(&rename_hook_cond);
		while (!rename_hook_release)
			g_cond_wait(&rename_hook_cond, &rename_hook_lock);
	}
	g_mutex_unlock(&rename_hook_lock);
	return rename_hook_mode != RENAME_HOOK_FAIL;
}

static void init_rename_hook(RenameHookMode mode)
{
	g_mutex_init(&rename_hook_lock);
	g_cond_init(&rename_hook_cond);
	rename_hook_mode = mode;
	rename_hook_entered = FALSE;
	rename_hook_release = FALSE;
	config_persist_test_set_hook(rename_hook);
}

static void clear_rename_hook(void)
{
	config_persist_test_set_hook(NULL);
	g_mutex_clear(&rename_hook_lock);
	g_cond_clear(&rename_hook_cond);
}

static gboolean wait_rename_hook_entered(void)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	gboolean entered;

	g_mutex_lock(&rename_hook_lock);
	while (!rename_hook_entered &&
	       g_get_monotonic_time() < deadline)
		g_cond_wait_until(&rename_hook_cond, &rename_hook_lock,
				  deadline);
	entered = rename_hook_entered;
	g_mutex_unlock(&rename_hook_lock);
	return entered;
}

static void release_rename_hook(void)
{
	g_mutex_lock(&rename_hook_lock);
	rename_hook_release = TRUE;
	g_cond_broadcast(&rename_hook_cond);
	g_mutex_unlock(&rename_hook_lock);
}

static gboolean wait_store_idle(EqPresetStore *store)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (eqp_store_shutdown_pending(store) &&
	       g_get_monotonic_time() < deadline)
		g_usleep(1000);
	return !eqp_store_shutdown_pending(store);
}

static gboolean preset_timer_fired;

static gboolean preset_timer_cb(gpointer data)
{
	(void) data;
	preset_timer_fired = TRUE;
	return G_SOURCE_REMOVE;
}

void test_preset_shutdown_replacement(void)
{
	gchar *dir = setup_profile("preset-shutdown-replace");
	gchar *path = profile_path(dir, "eq.preset");
	gchar *content;
	EqPresetStore *store, *reloaded;
	gfloat bands[EQP_BANDS] = { 0 };
	gint64 started, elapsed;

	bands[0] = 1.5f;
	write_text(path, newer_preset);
	store = eqp_store_new();
	eqp_store_load(store);
	init_rename_hook(RENAME_HOOK_BLOCK);
	eqp_store_save(store, FALSE, "Fresh", 1.5f, bands);
	g_assert_true(wait_rename_hook_entered());
	started = g_get_monotonic_time();
	eqp_store_shutdown_begin(store);
	elapsed = g_get_monotonic_time() - started;
	g_assert_cmpint(elapsed, <, 100 * G_TIME_SPAN_MILLISECOND);
	g_assert_true(eqp_store_shutdown_pending(store));
	preset_timer_fired = FALSE;
	g_timeout_add(10, preset_timer_cb, NULL);
	while (!preset_timer_fired)
		g_main_context_iteration(NULL, TRUE);
	g_assert_true(eqp_store_shutdown_pending(store));
	content = read_text(path);
	g_assert_cmpstr(content, ==, newer_preset);
	g_free(content);
	release_rename_hook();
	g_assert_true(wait_store_idle(store));
	g_assert_null(eqp_store_shutdown_error(store));
	content = read_text(path);
	g_assert_nonnull(strstr(content, "Preset1=Fresh"));
	g_assert_nonnull(strstr(content, "GainFormat=db-v1"));
	g_free(content);
	eqp_store_free(store);
	clear_rename_hook();
	reloaded = eqp_store_new();
	eqp_store_load(reloaded);
	g_assert_nonnull(eqp_store_find(reloaded, FALSE, "Fresh"));
	eqp_store_free(reloaded);
	g_free(path);
	teardown_profile(dir);
}

void test_preset_shutdown_failure_keeps_valid_file(void)
{
	gchar *dir = setup_profile("preset-shutdown-fail");
	gchar *path = profile_path(dir, "eq.preset");
	gchar *content, *error;
	EqPresetStore *store, *reloaded;
	gfloat bands[EQP_BANDS] = { 0 };

	bands[0] = 2.5f;
	write_text(path, newer_preset);
	store = eqp_store_new();
	eqp_store_load(store);
	init_rename_hook(RENAME_HOOK_FAIL);
	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING,
			      "*Failed to save equalizer preset store*");
	eqp_store_save(store, FALSE, "Fresh", 2.5f, bands);
	eqp_store_shutdown_begin(store);
	g_assert_true(wait_store_idle(store));
	g_test_assert_expected_messages();
	g_assert_false(eqp_store_shutdown_pending(store));
	error = eqp_store_shutdown_error(store);
	g_assert_nonnull(error);
	g_assert_nonnull(strstr(error, "eq.preset"));
	g_assert_nonnull(strstr(error, "rename:"));
	g_free(error);
	content = read_text(path);
	g_assert_cmpstr(content, ==, newer_preset);
	g_free(content);
	rename_hook_mode = RENAME_HOOK_PASS;
	eqp_store_shutdown_retry(store);
	g_assert_true(wait_store_idle(store));
	g_assert_null(eqp_store_shutdown_error(store));
	content = read_text(path);
	g_assert_nonnull(strstr(content, "Preset1=Fresh"));
	g_free(content);
	eqp_store_free(store);
	clear_rename_hook();
	reloaded = eqp_store_new();
	eqp_store_load(reloaded);
	g_assert_nonnull(eqp_store_find(reloaded, FALSE, "Fresh"));
	eqp_store_free(reloaded);
	g_free(path);
	teardown_profile(dir);
}
