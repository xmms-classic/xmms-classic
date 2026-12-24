/*  XMMS - Cross-platform multimedia player
 *
 *  The vis client host lifecycle in the player core: enable spawns one
 *  host process per enabled plugin and persists the enabled set,
 *  disable terminates that plugin's child, a child exiting marks the
 *  plugin disabled, and the core reaps every child on exit. The tests
 *  assert live processes and the configuration file, never internal
 *  bookkeeping.
 *
 *  GLib caches the home directory on first use, so main() installs one
 *  scratch HOME before any GLib call; the tests share it and run in
 *  registration order.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <glib.h>
#include <glib/gstdio.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../xmms/vis_host_lifecycle.h"

#ifndef XMMS_VIS_BUILD_PATH
#define XMMS_VIS_BUILD_PATH "../vis/xmms-vis"
#endif

#define MODULE_ALPHA "/build/plugins/VisClient/libalpha.so"
#define MODULE_ZULU "/build/plugins/VisClient/libzulu.so"

static gchar *scratch_home;
static gchar *config_path;

static gint spawn_calls;
static gint last_session;
static gchar *last_host_path;
static gchar *last_module_path;
static GPid last_pid;
static GPid alpha_pid;
static GPid zulu_pid;
static gint kill_calls;
static GPid last_killed_pid;

/* The kill-hook harness: SIGTERM, then SIGKILL after the same short
 * grace the manager allows. */
static void test_reap_child(GPid pid)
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

/* Records the termination request, then performs the real reap. */
static void test_record_and_reap_child(GPid pid)
{
	kill_calls++;
	last_killed_pid = pid;
	test_reap_child(pid);
}

/* Spawns a real, harmless process to assert through the kernel. */
static gboolean fake_spawn(const gchar *host_path, gint session_id,
			   const gchar *module_path, GPid *pid_out,
			   GError **error)
{
	gchar *sleeper = g_find_program_in_path("sleep");
	const gchar *argv[] = { NULL, "30", NULL };

	spawn_calls++;
	g_free(last_host_path);
	last_host_path = g_strdup(host_path);
	last_session = session_id;
	g_free(last_module_path);
	last_module_path = g_strdup(module_path);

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
	last_pid = *pid_out;
	if (!strcmp(module_path, MODULE_ALPHA))
		alpha_pid = *pid_out;
	if (!strcmp(module_path, MODULE_ZULU))
		zulu_pid = *pid_out;
	return TRUE;
}

/* Same, but the child exits right away. */
static gboolean fake_spawn_exit(const gchar *host_path, gint session_id,
				const gchar *module_path, GPid *pid_out,
				GError **error)
{
	gchar *sleeper = g_find_program_in_path("sleep");
	const gchar *argv[] = { NULL, "0", NULL };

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

/* SIG_IGN survives execve: only SIGKILL ends this child. */
static void ignore_sigterm_in_child(gpointer data)
{
	(void) data;
	signal(SIGTERM, SIG_IGN);
}

/* The child ignores SIGTERM: the real kill path has to escalate. */
static gboolean fake_spawn_stubborn(const gchar *host_path, gint session_id,
				    const gchar *module_path, GPid *pid_out,
				    GError **error)
{
	gchar *sleeper = g_find_program_in_path("sleep");
	const gchar *argv[] = { NULL, "30", NULL };

	g_assert_nonnull(sleeper);
	argv[0] = sleeper;
	if (!g_spawn_async(NULL, (gchar **) argv, NULL,
			   G_SPAWN_DO_NOT_REAP_CHILD, ignore_sigterm_in_child,
			   NULL, pid_out, error))
	{
		g_free(sleeper);
		return FALSE;
	}
	g_free(sleeper);
	last_pid = *pid_out;
	alpha_pid = *pid_out;
	return TRUE;
}

static gboolean pid_is_alive(GPid pid)
{
	gint status = 0;

	return waitpid(pid, &status, WNOHANG) == 0;
}

/* The manager (or this harness) has already reaped it. */
static gboolean pid_is_reaped(GPid pid)
{
	gint status = 0;

	return waitpid(pid, &status, WNOHANG) == -1;
}

static gchar *config_contents(void)
{
	gchar *contents = NULL;

	if (!g_file_get_contents(config_path, &contents, NULL, NULL))
	{
		g_free(contents);
		return NULL;
	}
	return contents;
}

/* Iterates the default main context until the condition holds, so the
 * manager's child-exit watches get their chance to run. */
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

static gboolean alpha_disabled(gpointer data)
{
	(void) data;
	return !vis_host_lifecycle_enabled(MODULE_ALPHA);
}

static void reset_environment(void)
{
	gchar *dir = g_build_filename(scratch_home, ".xmms", NULL);

	g_mkdir_with_parents(dir, 0700);
	g_remove(config_path);
	g_free(dir);

	spawn_calls = 0;
	kill_calls = 0;
	last_session = 0;
	last_pid = 0;
	alpha_pid = 0;
	zulu_pid = 0;
	last_killed_pid = 0;
	g_free(last_host_path);
	g_free(last_module_path);
	last_host_path = NULL;
	last_module_path = NULL;
}

static void test_disable_escalates_when_the_child_lingers(void)
{
	GError *error = NULL;

	reset_environment();
	vis_host_lifecycle_set_spawn_func(fake_spawn_stubborn);
	vis_host_lifecycle_init(11);

	g_assert_true(vis_host_lifecycle_enable(MODULE_ALPHA, &error));
	g_assert_true(pid_is_alive(alpha_pid));

	/* The real termination has to end a child that shrugs off
	 * SIGTERM. */
	g_assert_true(vis_host_lifecycle_disable(MODULE_ALPHA));
	g_assert_true(pid_is_reaped(alpha_pid));
}

static void test_child_exit_disables_and_persists(void)
{
	GError *error = NULL;
	gchar *contents;

	reset_environment();
	vis_host_lifecycle_set_spawn_func(fake_spawn_exit);
	vis_host_lifecycle_set_kill_func(test_record_and_reap_child);
	vis_host_lifecycle_init(9);

	g_assert_true(vis_host_lifecycle_enable(MODULE_ALPHA, &error));
	contents = config_contents();
	g_assert_nonnull(strstr(contents,
				"enabled_vis_host_plugins=libalpha.so"));
	g_free(contents);

	/* The window went away on its own: disable and persist. */
	g_assert_true(wait_until(alpha_disabled, NULL));
	contents = config_contents();
	g_assert_nonnull(contents);
	g_assert_null(strstr(contents,
			     "enabled_vis_host_plugins=libalpha.so"));
	g_free(contents);
}

static void test_shutdown_reaps_every_child_and_keeps_the_set(void)
{
	GError *error = NULL;
	gchar *contents;

	reset_environment();
	vis_host_lifecycle_set_spawn_func(fake_spawn);
	vis_host_lifecycle_init(13);

	g_assert_true(vis_host_lifecycle_enable(MODULE_ALPHA, &error));
	g_assert_true(vis_host_lifecycle_enable(MODULE_ZULU, &error));

	vis_host_lifecycle_shutdown();
	g_assert_true(pid_is_reaped(alpha_pid));
	g_assert_true(pid_is_reaped(zulu_pid));
	g_assert_false(vis_host_lifecycle_enabled(MODULE_ALPHA));
	g_assert_false(vis_host_lifecycle_enabled(MODULE_ZULU));

	/* Quitting must not wipe the enabled set. */
	contents = config_contents();
	g_assert_nonnull(strstr(contents, "libalpha.so,libzulu.so"));
	g_free(contents);
}

static gboolean failing_spawn(const gchar *host_path, gint session_id,
			      const gchar *module_path, GPid *pid_out,
			      GError **error)
{
	(void) host_path;
	(void) session_id;
	(void) module_path;
	(void) pid_out;
	spawn_calls++;
	g_set_error(error, G_SPAWN_ERROR, G_SPAWN_ERROR_FAILED,
		    "no such file");
	return FALSE;
}

static void test_enable_failure_reports_and_persists_nothing(void)
{
	GError *error = NULL;
	gchar *contents;

	reset_environment();
	vis_host_lifecycle_set_spawn_func(failing_spawn);
	vis_host_lifecycle_init(17);

	g_assert_false(vis_host_lifecycle_enable(MODULE_ALPHA, &error));
	g_assert_nonnull(error);
	g_assert_cmpstr(error->message, ==, "no such file");
	g_error_free(error);
	g_assert_cmpint(spawn_calls, ==, 1);
	g_assert_false(vis_host_lifecycle_enabled(MODULE_ALPHA));
	contents = config_contents();
	g_assert_null(contents);
}

static void test_enabling_a_running_plugin_spawns_nothing(void)
{
	GError *error = NULL;

	reset_environment();
	vis_host_lifecycle_set_spawn_func(fake_spawn);
	vis_host_lifecycle_init(19);

	g_assert_true(vis_host_lifecycle_enable(MODULE_ALPHA, &error));
	g_assert_true(vis_host_lifecycle_enable(MODULE_ALPHA, &error));
	g_assert_cmpint(spawn_calls, ==, 1);
	g_assert_true(vis_host_lifecycle_enabled(MODULE_ALPHA));

	vis_host_lifecycle_shutdown();
}

static void test_disable_terminates_one_child_and_keeps_the_rest(void)
{
	GError *error = NULL;
	gchar *contents;

	reset_environment();
	vis_host_lifecycle_set_spawn_func(fake_spawn);
	vis_host_lifecycle_set_kill_func(test_record_and_reap_child);
	vis_host_lifecycle_init(7);

	g_assert_true(vis_host_lifecycle_enable(MODULE_ALPHA, &error));
	g_assert_true(vis_host_lifecycle_enable(MODULE_ZULU, &error));
	g_assert_true(pid_is_alive(alpha_pid));
	g_assert_true(pid_is_alive(zulu_pid));
	contents = config_contents();
	g_assert_nonnull(strstr(contents,
				"enabled_vis_host_plugins=libalpha.so,libzulu.so"));
	g_free(contents);

	g_assert_true(vis_host_lifecycle_disable(MODULE_ALPHA));
	g_assert_cmpint(kill_calls, ==, 1);
	g_assert_cmpuint(last_killed_pid, ==, alpha_pid);
	g_assert_false(vis_host_lifecycle_enabled(MODULE_ALPHA));
	g_assert_true(vis_host_lifecycle_enabled(MODULE_ZULU));
	g_assert_true(pid_is_alive(zulu_pid));
	contents = config_contents();
	g_assert_nonnull(strstr(contents,
				"enabled_vis_host_plugins=libzulu.so"));
	g_free(contents);

	/* Disabling something not running is a clean no-op. */
	g_assert_false(vis_host_lifecycle_disable(MODULE_ALPHA));

	vis_host_lifecycle_shutdown();
	g_assert_true(pid_is_reaped(zulu_pid));
}

static void test_enable_spawns_one_host_and_persists(void)
{
	GError *error = NULL;
	gchar *contents;

	reset_environment();
	vis_host_lifecycle_set_spawn_func(fake_spawn);
	vis_host_lifecycle_set_kill_func(test_reap_child);
	vis_host_lifecycle_init(42);

	g_assert_true(vis_host_lifecycle_enable(MODULE_ALPHA, &error));
	g_assert_no_error(error);
	g_assert_cmpint(spawn_calls, ==, 1);
	g_assert_cmpint(last_session, ==, 42);
	g_assert_cmpstr(last_module_path, ==, MODULE_ALPHA);
	g_assert_nonnull(last_host_path);
	g_assert_true(vis_host_lifecycle_enabled(MODULE_ALPHA));
	g_assert_true(pid_is_alive(last_pid));

	/* The set lands in the configuration file. */
	contents = config_contents();
	g_assert_nonnull(contents);
	g_assert_nonnull(strstr(contents,
				"enabled_vis_host_plugins=libalpha.so"));
	g_free(contents);

	vis_host_lifecycle_shutdown();
	g_assert_false(vis_host_lifecycle_enabled(MODULE_ALPHA));
}

int main(int argc, char **argv)
{
	gint result;

	scratch_home = g_dir_make_tmp("xmms-vis-lifecycle-XXXXXX", NULL);
	g_assert_nonnull(scratch_home);
	g_setenv("HOME", scratch_home, TRUE);
	config_path = g_build_filename(scratch_home, ".xmms", "config",
				       NULL);

	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/vis-host-lifecycle/enable-spawns-and-persists",
			test_enable_spawns_one_host_and_persists);
	g_test_add_func("/vis-host-lifecycle/disable-terminates-one-child",
			test_disable_terminates_one_child_and_keeps_the_rest);
	g_test_add_func("/vis-host-lifecycle/child-exit-disables-and-persists",
			test_child_exit_disables_and_persists);
	g_test_add_func("/vis-host-lifecycle/disable-escalates",
			test_disable_escalates_when_the_child_lingers);
	g_test_add_func("/vis-host-lifecycle/shutdown-reaps-and-keeps-set",
			test_shutdown_reaps_every_child_and_keeps_the_set);
	g_test_add_func("/vis-host-lifecycle/enable-failure-reports",
			test_enable_failure_reports_and_persists_nothing);
	g_test_add_func("/vis-host-lifecycle/enable-is-idempotent",
			test_enabling_a_running_plugin_spawns_nothing);

	result = g_test_run();
	g_free(config_path);
	g_free(scratch_home);
	return result;
}
