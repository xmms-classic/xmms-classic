/*  XMMS - Cross-platform multimedia player
 *
 *  Failure handling in the vis client host lifecycle: an interactive
 *  enable whose child exits inside the startup grace window is
 *  reported once with its exit status, while restore, user disable and
 *  shutdown stay silent. Teardown is bounded: a child that ignores
 *  SIGTERM costs one short grace period, and shutdown signals every
 *  child before a single shared wait instead of multiplying the stall
 *  per child.
 *
 *  The tests assert callbacks, live processes and the configuration
 *  file. GLib caches the home directory on first use, so
 *  main() installs one scratch HOME in TMPDIR before any GLib call.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <errno.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <signal.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../libxmms/configfile.h"
#include "../xmms/vis_host_lifecycle.h"

#define MODULE_ALPHA "/build/plugins/VisClient/libalpha.so"
#define MODULE_ZULU "/build/plugins/VisClient/libzulu.so"
#define MODULE_BETA "/build/plugins/VisClient/libbeta.so"

static gchar *scratch_home;
static gchar *config_path;

static gint report_calls;
static gchar *report_path;
static gint report_status;
static gint spawn_calls;
static GPid alpha_pid;
static GPid zulu_pid;
static GPid beta_pid;
static GPid spawned_pids[8];
static gint spawned_count;

static void record_report(const gchar *module_path, gint status)
{
	report_calls++;
	g_free(report_path);
	report_path = g_strdup(module_path);
	report_status = status;
}

static gboolean spawn_sleeper(const gchar *module_path, GPid *pid_out,
			      const gchar *seconds, gpointer child_setup)
{
	gchar *sleeper = g_find_program_in_path("sleep");
	const gchar *argv[] = { NULL, seconds, NULL };
	gboolean spawned;

	g_assert_nonnull(sleeper);
	argv[0] = sleeper;
	spawn_calls++;
	spawned = g_spawn_async(NULL, (gchar **) argv, NULL,
				G_SPAWN_DO_NOT_REAP_CHILD, child_setup,
				NULL, pid_out, NULL);
	g_free(sleeper);
	if (!spawned)
		return FALSE;
	if (spawned_count < (gint) G_N_ELEMENTS(spawned_pids))
		spawned_pids[spawned_count++] = *pid_out;
	if (!strcmp(module_path, MODULE_ALPHA))
		alpha_pid = *pid_out;
	if (!strcmp(module_path, MODULE_ZULU))
		zulu_pid = *pid_out;
	if (!strcmp(module_path, MODULE_BETA))
		beta_pid = *pid_out;
	return TRUE;
}

/* Exits right away, like a host without a display or a dead session. */
static gboolean fake_spawn_exit(const gchar *host_path, gint session_id,
				const gchar *module_path, GPid *pid_out,
				GError **error)
{
	(void) host_path;
	(void) session_id;
	(void) error;
	return spawn_sleeper(module_path, pid_out, "0", NULL);
}

/* A normal child the user disables or the core shuts down. */
static gboolean fake_spawn(const gchar *host_path, gint session_id,
			   const gchar *module_path, GPid *pid_out,
			   GError **error)
{
	(void) host_path;
	(void) session_id;
	(void) error;
	return spawn_sleeper(module_path, pid_out, "30", NULL);
}

/* The first child exits immediately; a later toggle gets a live host. */
static gboolean fake_spawn_first_exit(const gchar *host_path,
				      gint session_id,
				      const gchar *module_path, GPid *pid_out,
				      GError **error)
{
	(void) host_path;
	(void) session_id;
	(void) error;
	return spawn_sleeper(module_path, pid_out,
			     spawn_calls == 0 ? "0" : "30", NULL);
}

/* SIG_IGN survives execve: only SIGKILL ends this child. */
static void ignore_sigterm_in_child(gpointer data)
{
	(void) data;
	signal(SIGTERM, SIG_IGN);
}

static gboolean fake_spawn_stubborn(const gchar *host_path, gint session_id,
				    const gchar *module_path, GPid *pid_out,
				    GError **error)
{
	(void) host_path;
	(void) session_id;
	(void) error;
	return spawn_sleeper(module_path, pid_out, "30",
			     ignore_sigterm_in_child);
}

static gboolean pid_is_gone(GPid pid)
{
	return pid > 0 && kill(pid, 0) == -1 && errno == ESRCH;
}

static gboolean pump_until_gone(GPid pid)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (!pid_is_gone(pid))
	{
		if (g_get_monotonic_time() > deadline)
			return FALSE;
		g_main_context_iteration(NULL, TRUE);
	}
	return TRUE;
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

static gboolean wait_until_disabled(gpointer data)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (vis_host_lifecycle_enabled(data))
	{
		if (g_get_monotonic_time() > deadline)
			return FALSE;
		g_main_context_iteration(NULL, TRUE);
	}
	return TRUE;
}

static void reset_environment(void)
{
	gchar *dir = g_build_filename(scratch_home, ".xmms", NULL);

	g_mkdir_with_parents(dir, 0700);
	g_remove(config_path);
	g_free(dir);
	report_calls = 0;
	g_free(report_path);
	report_path = NULL;
	report_status = 0;
	spawn_calls = 0;
	spawned_count = 0;
	alpha_pid = 0;
	zulu_pid = 0;
	beta_pid = 0;
	vis_host_lifecycle_set_spawn_func(fake_spawn);
	vis_host_lifecycle_set_exit_report_func(record_report);
}

static void test_interactive_early_exit_reports_once(void)
{
	GError *error = NULL;
	gchar *value;
	gboolean exited;
	gint exit_code;

	reset_environment();
	vis_host_lifecycle_set_spawn_func(fake_spawn_exit);
	vis_host_lifecycle_init(31);

	g_assert_true(vis_host_lifecycle_enable(MODULE_ALPHA, &error));
	g_assert_no_error(error);
	g_assert_true(wait_until_disabled(MODULE_ALPHA));

	exited = WIFEXITED(report_status);
	exit_code = exited ? WEXITSTATUS(report_status) : -1;
	g_assert_cmpint(report_calls, ==, 1);
	g_assert_cmpstr(report_path, ==, MODULE_ALPHA);
	g_assert_true(exited);
	g_assert_cmpint(exit_code, ==, 0);

	/* The failed plugin stays disabled and out of the saved set. */
	g_assert_false(vis_host_lifecycle_enabled(MODULE_ALPHA));
	value = read_enabled_set();
	g_assert_null(value);
}

static void test_restore_early_exit_does_not_report(void)
{
	GList *registry = NULL;
	VisHostPluginEntry *entry;

	reset_environment();
	entry = g_new0(VisHostPluginEntry, 1);
	entry->path = g_strdup(MODULE_ALPHA);
	entry->description = g_strdup("Alpha");
	registry = g_list_append(registry, entry);
	write_enabled_set("libalpha.so");
	vis_host_lifecycle_set_spawn_func(fake_spawn_exit);
	vis_host_lifecycle_init(32);

	vis_host_lifecycle_restore(registry);
	g_assert_true(wait_until_disabled(MODULE_ALPHA));

	g_assert_cmpint(report_calls, ==, 0);
	g_assert_false(vis_host_lifecycle_enabled(MODULE_ALPHA));

	vis_host_lifecycle_shutdown();
	g_free(entry->path);
	g_free(entry->description);
	g_free(entry);
	g_list_free(registry);
}

static void test_user_disable_does_not_report(void)
{
	GError *error = NULL;

	reset_environment();
	vis_host_lifecycle_init(33);

	g_assert_true(vis_host_lifecycle_enable(MODULE_ALPHA, &error));
	g_assert_true(vis_host_lifecycle_disable(MODULE_ALPHA));
	g_assert_cmpint(report_calls, ==, 0);
	g_assert_true(pump_until_gone(alpha_pid));
}

static void test_shutdown_does_not_report(void)
{
	GError *error = NULL;

	reset_environment();
	vis_host_lifecycle_init(34);

	g_assert_true(vis_host_lifecycle_enable(MODULE_ALPHA, &error));
	vis_host_lifecycle_shutdown();

	g_assert_cmpint(report_calls, ==, 0);
	g_assert_true(pid_is_gone(alpha_pid));
}

static void test_disable_of_a_stubborn_child_is_bounded(void)
{
	GError *error = NULL;

	reset_environment();
	vis_host_lifecycle_set_spawn_func(fake_spawn_stubborn);
	vis_host_lifecycle_init(35);

	g_assert_true(vis_host_lifecycle_enable(MODULE_ALPHA, &error));
	g_assert_true(vis_host_lifecycle_disable(MODULE_ALPHA));
	g_assert_false(pid_is_gone(alpha_pid));
	g_assert_true(pump_until_gone(alpha_pid));
}

static void test_rapid_toggle_after_early_exit_keeps_new_host(void)
{
	GError *error = NULL;
	GPid old_pid;
	GPid new_pid;
	gchar *value;

	reset_environment();
	vis_host_lifecycle_set_spawn_func(fake_spawn_first_exit);
	vis_host_lifecycle_init(37);

	g_assert_true(vis_host_lifecycle_enable(MODULE_ALPHA, &error));
	old_pid = spawned_pids[0];
	g_assert_true(vis_host_lifecycle_disable(MODULE_ALPHA));
	g_assert_true(vis_host_lifecycle_enable(MODULE_ALPHA, &error));
	g_assert_cmpint(spawn_calls, ==, 2);
	new_pid = spawned_pids[1];
	g_assert_cmpint(new_pid, !=, old_pid);

	/* The early exit is observed after the toggle; it must stay silent
	 * and leave the new host enabled. */
	g_assert_true(pump_until_gone(old_pid));
	g_assert_cmpint(report_calls, ==, 0);
	g_assert_true(vis_host_lifecycle_enabled(MODULE_ALPHA));
	value = read_enabled_set();
	g_assert_cmpstr(value, ==, "libalpha.so");
	g_free(value);

	vis_host_lifecycle_shutdown();
	g_assert_true(pid_is_gone(new_pid));
	g_assert_cmpint(report_calls, ==, 0);
}

static void test_shutdown_of_many_stubborn_children_shares_one_wait(void)
{
	GError *error = NULL;

	reset_environment();
	vis_host_lifecycle_set_spawn_func(fake_spawn_stubborn);
	vis_host_lifecycle_init(36);

	g_assert_true(vis_host_lifecycle_enable(MODULE_ALPHA, &error));
	g_assert_true(vis_host_lifecycle_enable(MODULE_ZULU, &error));
	g_assert_true(vis_host_lifecycle_enable(MODULE_BETA, &error));
	g_assert_true(vis_host_lifecycle_disable(MODULE_ALPHA));

	vis_host_lifecycle_shutdown();

	g_assert_true(pid_is_gone(alpha_pid));
	g_assert_true(pid_is_gone(zulu_pid));
	g_assert_true(pid_is_gone(beta_pid));
}

static gboolean shutdown_loop_tick_fired;

static gboolean shutdown_loop_tick(gpointer data)
{
	(void) data;
	shutdown_loop_tick_fired = TRUE;
	return G_SOURCE_REMOVE;
}

static void test_shutdown_begin_keeps_main_loop_responsive(void)
{
	GError *error = NULL;
	gint64 started, elapsed;
	gint64 deadline;

	reset_environment();
	vis_host_lifecycle_set_spawn_func(fake_spawn_stubborn);
	vis_host_lifecycle_init(38);
	g_assert_true(vis_host_lifecycle_enable(MODULE_ALPHA, &error));
	g_assert_false(pid_is_gone(alpha_pid));
	shutdown_loop_tick_fired = FALSE;
	g_timeout_add(20, shutdown_loop_tick, NULL);
	started = g_get_monotonic_time();
	vis_host_lifecycle_shutdown_begin();
	elapsed = g_get_monotonic_time() - started;
	g_assert_cmpint(elapsed, <, 100 * G_TIME_SPAN_MILLISECOND);
	g_assert_true(vis_host_lifecycle_shutdown_pending());
	g_assert_false(pid_is_gone(alpha_pid));
	deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	while ((!shutdown_loop_tick_fired || !pid_is_gone(alpha_pid)) &&
	       g_get_monotonic_time() < deadline)
		g_main_context_iteration(NULL, TRUE);
	g_assert_true(shutdown_loop_tick_fired);
	g_assert_true(pid_is_gone(alpha_pid));
	g_assert_false(vis_host_lifecycle_shutdown_pending());
	g_assert_cmpint(report_calls, ==, 0);
	g_assert_false(vis_host_lifecycle_enabled(MODULE_ALPHA));
	vis_host_lifecycle_shutdown();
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

	scratch_home = g_dir_make_tmp("xmms-vis-early-exit-XXXXXX", NULL);
	g_assert_nonnull(scratch_home);
	g_setenv("HOME", scratch_home, TRUE);
	config_path = g_build_filename(scratch_home, ".xmms", "config",
				       NULL);

	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/vis-host-early-exit/interactive-reports-once",
			test_interactive_early_exit_reports_once);
	g_test_add_func("/vis-host-early-exit/restore-silent",
			test_restore_early_exit_does_not_report);
	g_test_add_func("/vis-host-early-exit/user-disable-silent",
			test_user_disable_does_not_report);
	g_test_add_func("/vis-host-early-exit/shutdown-silent",
			test_shutdown_does_not_report);
	g_test_add_func("/vis-host-early-exit/disable-bounded",
			test_disable_of_a_stubborn_child_is_bounded);
	g_test_add_func("/vis-host-early-exit/rapid-toggle-keeps-new-host",
			test_rapid_toggle_after_early_exit_keeps_new_host);
	g_test_add_func("/vis-host-early-exit/shutdown-bounded",
			test_shutdown_of_many_stubborn_children_shares_one_wait);
	g_test_add_func("/vis-host-early-exit/shutdown-begin-keeps-loop-responsive",
			test_shutdown_begin_keeps_main_loop_responsive);

	result = g_test_run();
	g_free(report_path);
	g_free(config_path);
	remove_scratch_home();
	g_free(scratch_home);
	return result;
}
