/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "libxmms/xmmsctrl.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

static gchar *shutdown_runtime;

static gboolean wait_child_status(GPid child, gint *status_out)
{
	guint attempt;

	for (attempt = 0; attempt < WINDOW_WAIT_ATTEMPTS; attempt++)
	{
		pid_t got = waitpid(child, status_out, WNOHANG);

		if (got == child)
			return TRUE;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}
	return FALSE;
}

static gboolean wait_for_file_text(const gchar *path, const gchar *needle)
{
	guint attempt;

	for (attempt = 0; attempt < WINDOW_WAIT_ATTEMPTS; attempt++)
	{
		gchar *contents = NULL;

		if (g_file_get_contents(path, &contents, NULL, NULL))
		{
			gboolean found = strstr(contents, needle) != NULL;

			g_free(contents);
			if (found)
				return TRUE;
		}
		g_usleep(WINDOW_WAIT_DELAY_US);
	}
	return FALSE;
}

static gchar *make_shutdown_profile(const gchar *name)
{
	gchar *dir = g_build_filename(shutdown_runtime, name, NULL);

	g_assert_cmpint(g_mkdir_with_parents(dir, 0700), ==, 0);
	return dir;
}

static void write_profile_config(const gchar *dir, const gchar *content)
{
	gchar *path = g_build_filename(dir, "config", NULL);
	gboolean ok = g_file_set_contents(path, content, -1, NULL);

	g_assert_true(ok);
	g_free(path);
}

static gchar *read_file_assert(const gchar *path)
{
	gchar *contents = NULL;
	gboolean ok = g_file_get_contents(path, &contents, NULL, NULL);

	g_assert_true(ok);
	return contents;
}

static void assert_clean_exit(gint status)
{
	gboolean exited = WIFEXITED(status);
	gint code = exited ? WEXITSTATUS(status) : -1;

	g_assert_true(exited);
	g_assert_cmpint(code, ==, 0);
}

static gchar *profile_file(const gchar *dir, const gchar *name)
{
	return g_build_filename(dir, name, NULL);
}

static gboolean wait_for_input_focus(Display *display, Window window)
{
	guint attempt;

	for (attempt = 0; attempt < WINDOW_WAIT_ATTEMPTS; attempt++)
	{
		Window focus = None;
		int revert = RevertToNone;

		XGetInputFocus(display, &focus, &revert);
		if (focus == window)
			return TRUE;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}
	return FALSE;
}

static void send_key_to_window(Display *display, Window window,
			       KeySym keysym)
{
	KeyCode code = XKeysymToKeycode(display, keysym);

	g_assert_cmpuint(code, !=, 0);
	XSetInputFocus(display, window, RevertToParent, CurrentTime);
	XSync(display, False);
	g_assert_true(wait_for_input_focus(display, window));
	g_assert_true(XTestFakeKeyEvent(display, code, True, CurrentTime));
	g_assert_true(XTestFakeKeyEvent(display, code, False, CurrentTime));
	XSync(display, False);
}

static void test_clean_restart(void)
{
	gchar *profile = make_shutdown_profile("shutdown-clean");
	gchar *config_path = profile_file(profile, "config");
	gchar *log_path = g_build_filename(shutdown_runtime,
					   "xmms-shutdown-clean.log", NULL);
	gchar *display_name = NULL;
	Display *display;
	GPid xvfb = 0;
	GPid core = 0;
	gint status = -1;
	const gchar *args[] = { XMMS_BINARY, NULL };
	const gchar *config =
		"[xmms]\nplaylist_visible=FALSE\n"
		"equalizer_visible=FALSE\n"
		"[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n";
	guint round;

	write_profile_config(profile, config);
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	for (round = 0; round < 2; round++)
	{
		test_spawn_on_display(display_name, args, "XMMS_USER_DIR",
				      profile, NULL, NULL, log_path, &core);
		g_assert_cmpuint(test_wait_for_window(display, "XMMS"), !=, None);
		xmms_remote_quit(0);
		g_assert_true(wait_child_status(core, &status));
		g_spawn_close_pid(core);
		assert_clean_exit(status);
	}
	g_assert_cmpuint(test_wait_for_window_gone_attempts(
				 display, "XMMS", WINDOW_WAIT_ATTEMPTS), ==, None);
	g_assert_true(wait_for_file_text(config_path, "[xmms]"));
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	g_free(log_path);
	g_free(display_name);
	test_terminate_child(xvfb);
	g_free(config_path);
	g_free(profile);
}

static void test_failed_shutdown_save_reports_and_recovers(void)
{
	gchar *profile = make_shutdown_profile("shutdown-failed");
	gchar *config_path = profile_file(profile, "config");
	gchar *backup_path = g_strconcat(config_path, ".pre-db-v1.bak", NULL);
	gchar *log_path = g_build_filename(shutdown_runtime,
					   "xmms-shutdown-failed.log", NULL);
	gchar *trace_path = g_build_filename(shutdown_runtime,
					     "xmms-shutdown-failed.trace", NULL);
	gchar *display_name = NULL;
	Display *display;
	GPid xvfb = 0;
	GPid core = 0;
	gint status = -1;
	const gchar *args[] = { XMMS_BINARY, NULL };
	const gchar *initial =
		"[xmms]\nequalizer_gain_format=db-v1\n"
		"equalizer_preamp=0\nplaylist_visible=FALSE\n"
		"equalizer_visible=FALSE\n"
		"[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n";
	const gchar *legacy =
		"[xmms]\nequalizer_preamp=8\nplaylist_visible=FALSE\n"
		"equalizer_visible=FALSE\n"
		"[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n";
	gchar *contents;
	Window error_window;

	write_profile_config(profile, initial);
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	g_setenv("XMMS_TRACE", "1", TRUE);
	g_setenv("XMMS_TRACE_FILE", trace_path, TRUE);
	test_spawn_on_display(display_name, args, "XMMS_USER_DIR", profile,
			      NULL, NULL, log_path, &core);
	g_unsetenv("XMMS_TRACE");
	g_unsetenv("XMMS_TRACE_FILE");
	g_assert_cmpuint(test_wait_for_window(display, "XMMS"), !=, None);
	g_assert_true(wait_for_file_text(trace_path,
					 "\"stage\":\"player.tick.end\""));
	write_profile_config(profile, legacy);
	g_assert_cmpint(g_mkdir(backup_path, 0700), ==, 0);
	xmms_remote_quit(0);
	error_window = test_wait_for_window(display,
					    "Unable to save configuration");
	g_assert_cmpuint(error_window, !=, None);
	g_assert_true(test_child_alive(core));
	contents = read_file_assert(config_path);
	g_assert_cmpstr(contents, ==, legacy);
	g_free(contents);
	send_key_to_window(display, error_window, XK_Return);
	g_assert_true(wait_child_status(core, &status));
	g_spawn_close_pid(core);
	assert_clean_exit(status);
	g_assert_cmpuint(test_wait_for_window_gone_attempts(
				 display, "XMMS", WINDOW_WAIT_ATTEMPTS), ==, None);
	g_assert_cmpint(g_rmdir(backup_path), ==, 0);

	test_spawn_on_display(display_name, args, "XMMS_USER_DIR", profile,
			      NULL, NULL, log_path, &core);
	g_assert_cmpuint(test_wait_for_window(display, "XMMS"), !=, None);
	xmms_remote_quit(0);
	g_assert_true(wait_child_status(core, &status));
	g_spawn_close_pid(core);
	assert_clean_exit(status);
	g_assert_true(wait_for_file_text(config_path,
					 "equalizer_gain_format=db-v1"));
	contents = read_file_assert(backup_path);
	g_assert_cmpstr(contents, ==, legacy);
	g_free(contents);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	g_free(log_path);
	g_free(trace_path);
	g_free(display_name);
	test_terminate_child(xvfb);
	g_free(backup_path);
	g_free(config_path);
	g_free(profile);
}

void register_prefs_shutdown_launch_tests(const gchar *runtime_directory)
{
	shutdown_runtime = g_strdup(runtime_directory);
	g_test_add_func("/prefslaunch/shutdown-clean-restart",
			test_clean_restart);
	g_test_add_func("/prefslaunch/shutdown-failed-save-report",
			test_failed_shutdown_save_reports_and_recovers);
}
