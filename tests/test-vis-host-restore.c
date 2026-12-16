/*  XMMS - Cross-platform multimedia player
 *
 *  Startup restore of the persisted enabled vis host plugin set: the
 *  player core maps each remembered module basename to a registry
 *  entry and launches it through the lifecycle's enable path. A launch
 *  failure is logged and skipped without stopping the rest of the set.
 *  The tests assert spawned processes and the configuration file, never
 *  internal bookkeeping.
 *
 *  GLib caches the home directory on first use, so main() installs one
 *  scratch HOME in TMPDIR before any GLib call.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <glib.h>
#include <glib/gstdio.h>
#include <signal.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../xmms/vis_host_lifecycle.h"
#include "../xmms/vis_host_plugins.h"
#include "../libxmms/configfile.h"

#ifndef XMMS_VIS_BUILD_PATH
#define XMMS_VIS_BUILD_PATH "../vis/xmms-vis"
#endif

#define MODULE_ALPHA "/build/vis/plugins/alpha/.libs/libalpha.so"
#define MODULE_ZULU "/build/vis/plugins/zulu/.libs/libzulu.so"
#define MODULE_BETA "/build/vis/plugins/beta/.libs/libbeta.so"

static gchar *scratch_home;
static gchar *config_path;

static GPtrArray *spawned_paths;
static gint spawn_calls;
static gint last_session;

static void reset_recorder(void)
{
	spawn_calls = 0;
	last_session = 0;
	if (spawned_paths)
		g_ptr_array_set_size(spawned_paths, 0);
}

static void record_spawn(const gchar *module_path, gint session_id)
{
	spawn_calls++;
	last_session = session_id;
	g_ptr_array_add(spawned_paths, g_strdup(module_path));
}

static void reap_child(GPid pid)
{
	gint status = 0;
	guint attempt;

	kill(pid, SIGTERM);
	for (attempt = 0; attempt < 12; attempt++)
	{
		if (waitpid(pid, &status, WNOHANG) == pid)
			break;
		g_usleep(20000);
	}
	if (waitpid(pid, &status, WNOHANG) != pid)
	{
		kill(pid, SIGKILL);
		waitpid(pid, &status, 0);
	}
	g_spawn_close_pid(pid);
}

/* Spawns a harmless process so the lifecycle's bookkeeping rests on a
 * real child, like the toggle path does. */
static gboolean fake_spawn(const gchar *host_path, gint session_id,
			   const gchar *module_path, GPid *pid_out,
			   GError **error)
{
	gchar *sleeper = g_find_program_in_path("sleep");
	const gchar *argv[] = { NULL, "30", NULL };

	(void) host_path;
	record_spawn(module_path, session_id);
	g_assert_nonnull(sleeper);
	argv[0] = sleeper;
	if (!g_spawn_async(NULL, (gchar **) argv, NULL,
			   G_SPAWN_DO_NOT_REAP_CHILD, NULL, NULL, pid_out,
			   error))
	{
		g_free(sleeper);
		return FALSE;
	}
	g_free(sleeper);
	return TRUE;
}

/* The child exits immediately, as a window closed by hand would. */
static gboolean fake_spawn_exit(const gchar *host_path, gint session_id,
				const gchar *module_path, GPid *pid_out,
				GError **error)
{
	gchar *sleeper = g_find_program_in_path("sleep");
	const gchar *argv[] = { NULL, "0", NULL };

	(void) host_path;
	record_spawn(module_path, session_id);
	g_assert_nonnull(sleeper);
	argv[0] = sleeper;
	if (!g_spawn_async(NULL, (gchar **) argv, NULL,
			   G_SPAWN_DO_NOT_REAP_CHILD, NULL, NULL, pid_out,
			   error))
	{
		g_free(sleeper);
		return FALSE;
	}
	g_free(sleeper);
	return TRUE;
}

static gboolean spawn_failing_zulu(const gchar *host_path, gint session_id,
				   const gchar *module_path, GPid *pid_out,
				   GError **error)
{
	if (!strcmp(module_path, MODULE_ZULU))
	{
		record_spawn(module_path, session_id);
		g_set_error(error, G_SPAWN_ERROR, G_SPAWN_ERROR_FAILED,
			    "no such file");
		return FALSE;
	}
	return fake_spawn(host_path, session_id, module_path, pid_out, error);
}

static VisHostPluginEntry *entry_new(const gchar *path,
				     const gchar *description)
{
	VisHostPluginEntry *entry = g_new0(VisHostPluginEntry, 1);

	entry->path = g_strdup(path);
	entry->description = g_strdup(description);
	return entry;
}

static void entry_free(gpointer data)
{
	VisHostPluginEntry *entry = data;

	g_free(entry->path);
	g_free(entry->description);
	g_free(entry);
}

static GList *build_registry(void)
{
	GList *entries = NULL;

	entries = g_list_append(entries, entry_new(MODULE_ALPHA, "Alpha"));
	entries = g_list_append(entries, entry_new(MODULE_BETA, "Beta"));
	entries = g_list_append(entries, entry_new(MODULE_ZULU, "Zulu"));
	return entries;
}

static void write_enabled_set(const gchar *value)
{
	ConfigFile *cfgfile = xmms_cfg_open_file(config_path);

	if (!cfgfile)
		cfgfile = xmms_cfg_new();
	xmms_cfg_write_string(cfgfile, "xmms", "enabled_vis_host_plugins",
			      (gchar *) value);
	xmms_cfg_write_file(cfgfile, config_path);
	xmms_cfg_free(cfgfile);
}

static gchar *read_enabled_set(void)
{
	ConfigFile *cfgfile = xmms_cfg_open_file(config_path);
	gchar *value = NULL;

	if (!cfgfile)
		return NULL;
	if (!xmms_cfg_read_string(cfgfile, "xmms",
				  "enabled_vis_host_plugins", &value))
		value = NULL;
	xmms_cfg_free(cfgfile);
	return value;
}

static void reset_environment(void)
{
	gchar *dir = g_build_filename(scratch_home, ".xmms", NULL);

	g_mkdir_with_parents(dir, 0700);
	g_remove(config_path);
	g_free(dir);
	reset_recorder();
}

static gboolean alpha_disabled(gpointer data)
{
	(void) data;
	return !vis_host_lifecycle_enabled(MODULE_ALPHA);
}

static gboolean wait_until(gboolean (*condition)(gpointer data),
			   gpointer data)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (!condition(data))
	{
		if (g_get_monotonic_time() > deadline)
			return FALSE;
		g_main_context_iteration(NULL, TRUE);
	}
	return TRUE;
}

static gboolean spawned_only(const gchar *first)
{
	return spawn_calls == 1 &&
	       !strcmp(g_ptr_array_index(spawned_paths, 0), first);
}

static void test_restore_launches_the_persisted_set(void)
{
	GList *registry = build_registry();
	gchar *value;

	reset_environment();
	write_enabled_set("libalpha.so,libzulu.so");
	vis_host_lifecycle_set_spawn_func(fake_spawn);
	vis_host_lifecycle_set_kill_func(reap_child);
	vis_host_lifecycle_init(42);

	vis_host_lifecycle_restore(registry);

	g_assert_cmpint(spawn_calls, ==, 2);
	g_assert_cmpstr(g_ptr_array_index(spawned_paths, 0), ==, MODULE_ALPHA);
	g_assert_cmpstr(g_ptr_array_index(spawned_paths, 1), ==, MODULE_ZULU);
	g_assert_cmpint(last_session, ==, 42);
	g_assert_true(vis_host_lifecycle_enabled(MODULE_ALPHA));
	g_assert_true(vis_host_lifecycle_enabled(MODULE_ZULU));
	g_assert_false(vis_host_lifecycle_enabled(MODULE_BETA));

	/* The key the toggles wrote survives the round trip. */
	value = read_enabled_set();
	g_assert_cmpstr(value, ==, "libalpha.so,libzulu.so");
	g_free(value);

	vis_host_lifecycle_shutdown();
	g_list_free_full(registry, entry_free);
}

static void test_restore_launches_only_the_enabled_set(void)
{
	GList *registry = build_registry();
	gchar *value;

	reset_environment();
	write_enabled_set("libalpha.so");
	vis_host_lifecycle_set_spawn_func(fake_spawn);
	vis_host_lifecycle_set_kill_func(reap_child);
	vis_host_lifecycle_init(7);

	vis_host_lifecycle_restore(registry);

	g_assert_true(spawned_only(MODULE_ALPHA));
	g_assert_true(vis_host_lifecycle_enabled(MODULE_ALPHA));
	g_assert_false(vis_host_lifecycle_enabled(MODULE_ZULU));
	g_assert_false(vis_host_lifecycle_enabled(MODULE_BETA));

	value = read_enabled_set();
	g_assert_cmpstr(value, ==, "libalpha.so");
	g_free(value);

	vis_host_lifecycle_shutdown();
	g_list_free_full(registry, entry_free);
}

static void test_restore_skips_and_logs_a_failed_launch(void)
{
	GList *registry = build_registry();
	gchar *value;

	reset_environment();
	write_enabled_set("libalpha.so,libzulu.so");
	vis_host_lifecycle_set_spawn_func(spawn_failing_zulu);
	vis_host_lifecycle_set_kill_func(reap_child);
	vis_host_lifecycle_init(5);

	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING, "*libzulu.so*");
	vis_host_lifecycle_restore(registry);
	g_test_assert_expected_messages();

	g_assert_cmpint(spawn_calls, ==, 2);
	g_assert_true(vis_host_lifecycle_enabled(MODULE_ALPHA));
	g_assert_false(vis_host_lifecycle_enabled(MODULE_ZULU));

	/* A startup failure must not forget the user's preference: the
	 * next start retries it. */
	value = read_enabled_set();
	g_assert_cmpstr(value, ==, "libalpha.so,libzulu.so");
	g_free(value);

	vis_host_lifecycle_shutdown();
	g_list_free_full(registry, entry_free);
}

static void test_restore_skips_a_module_that_is_not_installed(void)
{
	GList *registry = build_registry();
	gchar *value;

	reset_environment();
	write_enabled_set("libghost.so,libalpha.so");
	vis_host_lifecycle_set_spawn_func(fake_spawn);
	vis_host_lifecycle_set_kill_func(reap_child);
	vis_host_lifecycle_init(11);

	g_test_expect_message(NULL, G_LOG_LEVEL_WARNING, "*libghost.so*");
	vis_host_lifecycle_restore(registry);
	g_test_assert_expected_messages();

	g_assert_true(spawned_only(MODULE_ALPHA));
	value = read_enabled_set();
	g_assert_cmpstr(value, ==, "libghost.so,libalpha.so");
	g_free(value);

	vis_host_lifecycle_shutdown();
	g_list_free_full(registry, entry_free);
}

static void test_restore_without_a_persisted_set_launches_nothing(void)
{
	GList *registry = build_registry();

	reset_environment();
	vis_host_lifecycle_set_spawn_func(fake_spawn);
	vis_host_lifecycle_set_kill_func(reap_child);
	vis_host_lifecycle_init(3);

	vis_host_lifecycle_restore(registry);

	g_assert_cmpint(spawn_calls, ==, 0);
	g_assert_null(read_enabled_set());

	vis_host_lifecycle_shutdown();
	g_list_free_full(registry, entry_free);
}

/* A window the user closed during an earlier session persisted its
 * removal, so the next start must not relaunch it. */
static void test_restart_after_a_hand_closed_window_launches_nothing(void)
{
	GList *registry = build_registry();
	gchar *value;

	reset_environment();
	write_enabled_set("libalpha.so");
	vis_host_lifecycle_set_spawn_func(fake_spawn_exit);
	vis_host_lifecycle_set_kill_func(reap_child);
	vis_host_lifecycle_init(21);

	/* Phase 1: the remembered plugin does launch, then exits on its
	 * own and its removal reaches the configuration file. */
	vis_host_lifecycle_restore(registry);
	g_assert_true(spawned_only(MODULE_ALPHA));
	g_assert_true(wait_until(alpha_disabled, NULL));
	value = read_enabled_set();
	g_assert_null(value);
	vis_host_lifecycle_shutdown();

	/* Phase 2: the next start launches nothing. */
	reset_recorder();
	vis_host_lifecycle_set_spawn_func(fake_spawn);
	vis_host_lifecycle_init(22);
	vis_host_lifecycle_restore(registry);
	g_assert_cmpint(spawn_calls, ==, 0);

	vis_host_lifecycle_shutdown();
	g_list_free_full(registry, entry_free);
}

static void remove_scratch_home(void)
{
	gchar *dir = g_build_filename(scratch_home, ".xmms", NULL);

	g_remove(config_path);
	g_rmdir(dir);
	g_rmdir(scratch_home);
	g_free(dir);
}

int main(int argc, char **argv)
{
	gint result;

	scratch_home = g_dir_make_tmp("xmms-vis-restore-XXXXXX", NULL);
	g_assert_nonnull(scratch_home);
	g_setenv("HOME", scratch_home, TRUE);
	config_path = g_build_filename(scratch_home, ".xmms", "config",
				       NULL);
	spawned_paths = g_ptr_array_new_with_free_func(g_free);

	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/vis-host-restore/launches-persisted-set",
			test_restore_launches_the_persisted_set);
	g_test_add_func("/vis-host-restore/only-enabled-set",
			test_restore_launches_only_the_enabled_set);
	g_test_add_func("/vis-host-restore/failed-launch-is-skipped",
			test_restore_skips_and_logs_a_failed_launch);
	g_test_add_func("/vis-host-restore/uninstalled-module-is-skipped",
			test_restore_skips_a_module_that_is_not_installed);
	g_test_add_func("/vis-host-restore/no-persisted-set",
			test_restore_without_a_persisted_set_launches_nothing);
	g_test_add_func("/vis-host-restore/closed-window-stays-closed",
			test_restart_after_a_hand_closed_window_launches_nothing);

	result = g_test_run();
	g_ptr_array_free(spawned_paths, TRUE);
	remove_scratch_home();
	g_free(config_path);
	g_free(scratch_home);
	return result;
}
