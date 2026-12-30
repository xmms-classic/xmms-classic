/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <errno.h>
#include <unistd.h>

#include "test-config-sync-support.h"
#include "xmms/vis_host_lifecycle.h"

static const gchar updates_config[] =
	"[xmms]\n"
	"equalizer_gain_format=db-v1\n"
	"equalizer_preamp=0\n"
	"dim_titlebar=FALSE\n"
	"snap_distance=10\n"
	"playlist_font=test-font\n"
	"pause_between_songs_time=2\n"
	"show_numbers_in_pl=TRUE\n"
	"[unrelated]\n"
	"keep=1\n"
	"[plugin]\n"
	"keep=old\n"
	"remove_me=yes\n"
	"[coverviewerxp]\n"
	"coverviewerxp_default_applied=TRUE\n";

static gboolean hook_block_pending;
static gboolean hook_fail_rename;
static gint hook_rename_attempts;
static gint hook_block_ack = -1;
static gint hook_block_release = -1;

static void make_pipe(gint pipefd[2])
{
	gint made = pipe(pipefd);

	g_assert_cmpint(made, ==, 0);
}

static void write_byte(gint fd, gchar byte)
{
	gssize written = write(fd, &byte, 1);

	g_assert_cmpint(written, ==, 1);
}

static gchar read_byte(gint fd)
{
	gchar byte = 0;
	gssize got = read(fd, &byte, 1);

	g_assert_cmpint(got, ==, 1);
	return byte;
}

static gboolean updates_hook(const gchar *phase, const gchar *filename)
{
	gchar *base = g_path_get_basename(filename);
	gboolean config = g_strcmp0(base, "config") == 0;

	g_free(base);
	if (config && g_strcmp0(phase, "before-lock") == 0 &&
	    hook_block_pending)
	{
		hook_block_pending = FALSE;
		write_byte(hook_block_ack, 'b');
		read_byte(hook_block_release);
	}
	if (config && g_strcmp0(phase, "rename") == 0)
	{
		hook_rename_attempts++;
		if (hook_fail_rename)
		{
			hook_fail_rename = FALSE;
			return FALSE;
		}
	}
	return TRUE;
}

static void reset_updates_hook(void)
{
	hook_block_pending = FALSE;
	hook_fail_rename = FALSE;
	hook_rename_attempts = 0;
	if (hook_block_ack >= 0)
		close(hook_block_ack);
	if (hook_block_release >= 0)
		close(hook_block_release);
	hook_block_ack = -1;
	hook_block_release = -1;
	config_persist_test_set_hook(NULL);
}

static void begin_updates_test(const gchar *name, gchar **dir,
			       gchar **path)
{
	config_save_shutdown_cleanup();
	reset_updates_hook();
	*dir = setup_profile(name);
	*path = profile_path(*dir, "config");
	write_text(*path, updates_config);
	read_config();
	config_persist_test_set_hook(updates_hook);
}

static void end_updates_test(gchar *dir, gchar *path)
{
	reset_updates_hook();
	config_save_shutdown_cleanup();
	g_free(path);
	teardown_profile(dir);
}

static void assert_config_value(const gchar *path, const gchar *section,
				const gchar *key, const gchar *expected)
{
	ConfigFile *file = xmms_cfg_open_file((gchar *) path);
	gchar *value = NULL;

	g_assert_nonnull(file);
	g_assert_true(xmms_cfg_read_string(file, (gchar *) section,
					   (gchar *) key, &value));
	g_assert_cmpstr(value, ==, expected);
	g_free(value);
	xmms_cfg_free(file);
}

static void assert_config_missing(const gchar *path, const gchar *section,
				  const gchar *key)
{
	ConfigFile *file = xmms_cfg_open_file((gchar *) path);
	gchar *value = NULL;

	g_assert_nonnull(file);
	g_assert_false(xmms_cfg_read_string(file, (gchar *) section,
					    (gchar *) key, &value));
	g_assert_null(value);
	xmms_cfg_free(file);
}

static void test_paused_plugin_write_merges_player_save(void)
{
	gchar *dir;
	gchar *path;
	gint ack_pipe[2];
	gint release_pipe[2];
	XmmsCfgChange change = { "plugin", "alpha", "one" };

	begin_updates_test("plugin-pause-interleave", &dir, &path);
	make_pipe(ack_pipe);
	make_pipe(release_pipe);
	hook_block_ack = ack_pipe[1];
	hook_block_release = release_pipe[0];
	hook_block_pending = TRUE;
	g_assert_true(xmms_cfg_apply_default_changes(&change, 1));
	g_assert_cmpint(read_byte(ack_pipe[0]), ==, 'b');
	cfg.dim_titlebar = TRUE;
	config_save_note_local("xmms", "dim_titlebar");
	save_config();
	write_byte(release_pipe[1], 'r');
	close(release_pipe[1]);
	close(ack_pipe[0]);
	g_assert_true(config_save_flush());
	assert_config_value(path, "plugin", "alpha", "one");
	assert_config_value(path, "xmms", "dim_titlebar", "TRUE");
	assert_config_int(path, "snap_distance", 10);
	assert_config_value(path, "unrelated", "keep", "1");
	assert_config_value(path, "plugin", "keep", "old");
	end_updates_test(dir, path);
}

static void test_plugin_update_overrides_existing_snapshot_key(void)
{
	gchar *dir;
	gchar *path;
	XmmsCfgChange changes[] = {
		{ "xmms", "dim_titlebar", "TRUE" },
		{ "xmms", "snap_distance", "25" }
	};

	begin_updates_test("plugin-existing-key", &dir, &path);
	g_assert_true(xmms_cfg_apply_default_changes(changes, 2));
	g_assert_true(config_save_flush());
	assert_config_value(path, "xmms", "dim_titlebar", "TRUE");
	assert_config_int(path, "snap_distance", 25);
	assert_config_value(path, "plugin", "keep", "old");
	assert_config_value(path, "plugin", "remove_me", "yes");
	end_updates_test(dir, path);
}

static void test_removals_and_later_same_key_edit(void)
{
	gchar *dir;
	gchar *path;
	XmmsCfgChange first[] = {
		{ "plugin", "keep", "first" },
		{ "plugin", "remove_me", NULL },
		{ "plugin", "added", "yes" }
	};
	XmmsCfgChange later = { "plugin", "keep", "second" };
	gchar *value = NULL;

	begin_updates_test("plugin-removal-order", &dir, &path);
	g_assert_true(xmms_cfg_apply_default_changes(first, 3));
	g_assert_true(xmms_cfg_apply_default_changes(&later, 1));
	g_assert_true(config_save_flush());
	g_assert_false(config_save_get_update("plugin", "keep", &value));
	assert_config_value(path, "plugin", "keep", "second");
	assert_config_value(path, "plugin", "added", "yes");
	assert_config_missing(path, "plugin", "remove_me");
	assert_config_value(path, "unrelated", "keep", "1");
	assert_config_int(path, "snap_distance", 10);
	end_updates_test(dir, path);
}

static void test_delayed_later_same_key_edit_wins(void)
{
	gchar *dir;
	gchar *path;
	gint ack_pipe[2];
	gint release_pipe[2];
	XmmsCfgChange first = { "plugin", "keep", "delayed-first" };
	XmmsCfgChange later = { "plugin", "keep", "delayed-second" };
	gchar *value = NULL;

	begin_updates_test("plugin-same-key-order", &dir, &path);
	make_pipe(ack_pipe);
	make_pipe(release_pipe);
	hook_block_ack = ack_pipe[1];
	hook_block_release = release_pipe[0];
	hook_block_pending = TRUE;
	g_assert_true(xmms_cfg_apply_default_changes(&first, 1));
	g_assert_cmpint(read_byte(ack_pipe[0]), ==, 'b');
	g_assert_true(xmms_cfg_apply_default_changes(&later, 1));
	g_assert_true(config_save_get_update("plugin", "keep", &value));
	g_assert_cmpstr(value, ==, "delayed-second");
	g_free(value);
	write_byte(release_pipe[1], 'r');
	close(release_pipe[1]);
	close(ack_pipe[0]);
	g_assert_true(config_save_flush());
	assert_config_value(path, "plugin", "keep", "delayed-second");
	assert_config_value(path, "plugin", "remove_me", "yes");
	assert_config_value(path, "unrelated", "keep", "1");
	end_updates_test(dir, path);
}

static void test_stale_full_file_copy_preserves_newer_edits(void)
{
	gchar *dir;
	gchar *path;
	ConfigFile *stale;
	ConfigFile *disk;
	XmmsCfgChange changes[] = {
		{ "plugin", "keep", "stale-edited" },
		{ "plugin", "remove_me", NULL }
	};

	begin_updates_test("plugin-stale-copy", &dir, &path);
	stale = xmms_cfg_open_file((gchar *) path);
	g_assert_nonnull(stale);
	cfg.snap_distance = 25;
	config_save_note_local("xmms", "snap_distance");
	save_config();
	g_assert_true(config_save_flush());
	disk = xmms_cfg_open_file((gchar *) path);
	g_assert_nonnull(disk);
	xmms_cfg_write_string(disk, "future", "added", "2");
	g_assert_true(xmms_cfg_write_file(disk, (gchar *) path));
	xmms_cfg_free(disk);
	xmms_cfg_write_string(stale, "plugin", "keep", "stale-edited");
	xmms_cfg_remove_key(stale, "plugin", "remove_me");
	xmms_cfg_free(stale);
	g_assert_true(xmms_cfg_apply_default_changes(changes, 2));
	g_assert_true(config_save_flush());
	assert_config_int(path, "snap_distance", 25);
	assert_config_value(path, "future", "added", "2");
	assert_config_value(path, "plugin", "keep", "stale-edited");
	assert_config_missing(path, "plugin", "remove_me");
	assert_config_value(path, "unrelated", "keep", "1");
	end_updates_test(dir, path);
}

static void test_failed_write_retry_keeps_valid_file(void)
{
	gchar *dir;
	gchar *path;
	gchar *original;
	gchar *contents;
	gchar *error;
	gchar *value = NULL;
	XmmsCfgChange change = { "plugin", "keep", "new" };

	begin_updates_test("plugin-write-retry", &dir, &path);
	original = read_text(path);
	hook_fail_rename = TRUE;
	xmms_cfg_lock_file();
	g_assert_true(xmms_cfg_apply_default_changes(&change, 1));
	xmms_cfg_unlock_file();
	g_assert_false(config_save_flush());
	g_assert_cmpint(hook_rename_attempts, ==, 1);
	contents = read_text(path);
	g_assert_cmpstr(contents, ==, original);
	g_free(contents);
	error = config_save_shutdown_error();
	g_assert_nonnull(error);
	g_assert_nonnull(strstr(error, "rename"));
	g_free(error);
	g_assert_true(config_save_get_update("plugin", "keep", &value));
	g_assert_cmpstr(value, ==, "new");
	g_free(value);
	value = NULL;
	xmms_cfg_lock_file();
	g_assert_true(xmms_cfg_apply_default_changes(&change, 1));
	xmms_cfg_unlock_file();
	g_assert_true(config_save_flush());
	g_assert_cmpint(hook_rename_attempts, ==, 2);
	g_assert_null(config_save_shutdown_error());
	g_assert_false(config_save_get_update("plugin", "keep", &value));
	assert_config_value(path, "plugin", "keep", "new");
	assert_config_value(path, "unrelated", "keep", "1");
	g_free(original);
	end_updates_test(dir, path);
}

static gint vis_spawn_calls;

static gboolean counting_vis_spawn(const gchar *host_path, gint session_id,
				   const gchar *module_path, GPid *pid_out,
				   GError **error)
{
	gchar *sleeper = g_find_program_in_path("sleep");
	const gchar *argv[] = { NULL, "30", NULL };
	gboolean spawned;

	(void) host_path;
	(void) session_id;
	(void) module_path;
	g_assert_nonnull(sleeper);
	argv[0] = sleeper;
	vis_spawn_calls++;
	spawned = g_spawn_async(NULL, (gchar **) argv, NULL,
				G_SPAWN_DO_NOT_REAP_CHILD, NULL, NULL,
				pid_out, error);
	g_free(sleeper);
	return spawned;
}

static void test_visualization_enable_disable_through_core(void)
{
	gchar *dir;
	gchar *path;
	const gchar *module = "/fake/plugins/VisClient/libalpha.so";
	VisHostPluginEntry entry = { (gchar *) module, "Alpha", FALSE, FALSE };
	GList *registry = NULL;
	GError *error = NULL;

	begin_updates_test("vis-enable-core", &dir, &path);
	vis_spawn_calls = 0;
	vis_host_lifecycle_set_spawn_func(counting_vis_spawn);
	vis_host_lifecycle_init(21);
	g_assert_true(vis_host_lifecycle_enable(module, &error));
	g_assert_no_error(error);
	cfg.dim_titlebar = TRUE;
	config_save_note_local("xmms", "dim_titlebar");
	save_config();
	g_assert_true(config_save_flush());
	g_assert_cmpint(vis_spawn_calls, ==, 1);
	assert_config_value(path, "xmms", "enabled_vis_host_plugins",
			    "libalpha.so");
	assert_config_value(path, "xmms", "dim_titlebar", "TRUE");
	assert_config_value(path, "unrelated", "keep", "1");

	vis_host_lifecycle_shutdown();
	registry = g_list_append(registry, &entry);
	vis_host_lifecycle_init(22);
	vis_host_lifecycle_restore(registry);
	g_assert_cmpint(vis_spawn_calls, ==, 2);
	g_assert_true(vis_host_lifecycle_enabled(module));
	g_assert_true(vis_host_lifecycle_disable(module));
	g_assert_true(config_save_flush());
	assert_config_missing(path, "xmms", "enabled_vis_host_plugins");
	assert_config_value(path, "unrelated", "keep", "1");
	assert_config_value(path, "xmms", "dim_titlebar", "TRUE");
	vis_host_lifecycle_shutdown();
	g_list_free(registry);
	vis_host_lifecycle_set_spawn_func(NULL);
	end_updates_test(dir, path);
}

void register_config_sync_update_tests(void);
void register_config_sync_update_tests(void)
{
	g_test_add_func("/config-sync/plugin-pause-interleave",
			test_paused_plugin_write_merges_player_save);
	g_test_add_func("/config-sync/plugin-existing-key",
			test_plugin_update_overrides_existing_snapshot_key);
	g_test_add_func("/config-sync/plugin-removal-order",
			test_removals_and_later_same_key_edit);
	g_test_add_func("/config-sync/plugin-same-key-order",
			test_delayed_later_same_key_edit_wins);
	g_test_add_func("/config-sync/plugin-stale-copy",
			test_stale_full_file_copy_preserves_newer_edits);
	g_test_add_func("/config-sync/plugin-write-retry",
			test_failed_write_retry_keeps_valid_file);
	g_test_add_func("/config-sync/vis-enable-core",
			test_visualization_enable_disable_through_core);
}
