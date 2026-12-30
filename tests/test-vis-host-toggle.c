/*  XMMS - Cross-platform multimedia player
 *
 *  Toggling vis host plugins end to end: the lifecycle manager spawns
 *  the real xmms-vis host on a throwaway Xvfb for the fixture modules,
 *  the windows appear and close as plugins are enabled and disabled,
 *  a host exiting on its own marks its plugin disabled, and the
 *  persisted enabled set tracks all of it.
 *
 *  GLib caches the home directory on first use, so main() installs one
 *  scratch HOME before any GLib call and the configuration file lands
 *  there.
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <X11/Xlib.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "test-vis-server.h"
#include "test-x11-capture.h"
#include "../xmms/vis_host_lifecycle.h"

#ifndef XMMS_VIS_BUILD_PATH
#define XMMS_VIS_BUILD_PATH "../vis/xmms-vis"
#endif
#define ALPHA_MODULE "vis-scan-plugins/plugins/VisClient/libalpha.so"
#define ZULU_MODULE "vis-scan-plugins/plugins/VisClient/libzulu.so"

#define WINDOW_WAIT_ATTEMPTS 250
#define WINDOW_WAIT_DELAY_US 20000

static gchar *scratch_home;
static gchar *config_path;
static gint change_calls;
static gchar *change_path;
static gboolean change_enabled;

static void lifecycle_changed(const gchar *module_path, gboolean enabled)
{
	change_calls++;
	g_free(change_path);
	change_path = g_strdup(module_path);
	change_enabled = enabled;
}

static void reset_changes(void)
{
	change_calls = 0;
	g_clear_pointer(&change_path, g_free);
	change_enabled = FALSE;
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

static void wait_for_window_state(Display *display, const gchar *title,
				  gboolean mapped)
{
	guint attempt;

	for (attempt = 0; attempt < WINDOW_WAIT_ATTEMPTS; attempt++)
	{
		gboolean found = test_find_mapped_window(display,
							 DefaultRootWindow(display),
							 title) != None;

		if (found == mapped)
			return;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}
	g_test_message("window '%s' never became %s", title,
		       mapped ? "mapped" : "unmapped");
	g_assert_not_reached();
}

static gboolean plugin_disabled(gpointer data)
{
	return !vis_host_lifecycle_enabled(data);
}

static void wait_until_disabled(const gchar *module_path)
{
	gint64 deadline = g_get_monotonic_time() + 8 * G_TIME_SPAN_SECOND;

	while (vis_host_lifecycle_enabled(module_path))
	{
		gint64 now = g_get_monotonic_time();

		if (now >= deadline)
		{
			g_test_message("%s never turned disabled",
				       module_path);
			g_assert_not_reached();
		}
		g_main_context_iteration(NULL, TRUE);
	}
}

static void test_toggle_launches_and_closes_windows(void)
{
	TestVisServer server;
	gint session = 5000 + (gint) (getpid() % 1000);
	gchar *display_name = NULL;
	gchar *alpha_path;
	gchar *zulu_path;
	Display *display;
	GPid xvfb = 0;
	gchar *contents;

	alpha_path = g_build_filename(g_get_current_dir(), ALPHA_MODULE,
				      NULL);
	zulu_path = g_build_filename(g_get_current_dir(), ZULU_MODULE,
				     NULL);

	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);

	/* The host children inherit this environment: they must land on
	 * the throwaway display and stay on the stable Cairo renderer. */
	test_vis_server_start(&server, session);
	g_setenv("DISPLAY", display_name, TRUE);
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);

	vis_host_lifecycle_init(session);

	/* Two plugins enabled at once: two host processes, two windows. */
	g_assert_true(vis_host_lifecycle_enable(alpha_path, NULL));
	g_assert_true(vis_host_lifecycle_enable(zulu_path, NULL));
	wait_for_window_state(display, "Alpha fixture", TRUE);
	wait_for_window_state(display, "Zulu fixture", TRUE);
	contents = config_contents();
	g_assert_nonnull(contents);
	g_assert_nonnull(strstr(contents,
				"enabled_vis_host_plugins=libalpha.so,libzulu.so"));
	g_assert_null(strstr(contents, "enabled_vplugins"));
	g_free(contents);

	/* Unticking one closes its window; the other one keeps running. */
	g_assert_true(vis_host_lifecycle_disable(alpha_path));
	wait_for_window_state(display, "Alpha fixture", FALSE);
	wait_for_window_state(display, "Zulu fixture", TRUE);
	contents = config_contents();
	g_assert_nonnull(strstr(contents,
				"enabled_vis_host_plugins=libzulu.so"));
	g_free(contents);

	/* The last window closes on its own (the core it talks to goes
	 * away), and the plugin turns disabled and persisted. */
	test_vis_server_stop(&server);
	wait_until_disabled(zulu_path);
	wait_for_window_state(display, "Zulu fixture", FALSE);
	contents = config_contents();
	g_assert_nonnull(contents);
	g_assert_null(strstr(contents, "enabled_vis_host_plugins"));
	g_free(contents);

	vis_host_lifecycle_shutdown();
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);

	g_free(zulu_path);
	g_free(alpha_path);
	g_free(display_name);
	test_terminate_child(xvfb);
}

static void test_rapid_toggle_keeps_new_host(void)
{
	TestVisServer server;
	gint session = 6000 + (gint) (getpid() % 1000);
	gchar *display_name = NULL;
	gchar *alpha_path;
	Display *display;
	GPid xvfb = 0;
	gint64 deadline;
	gchar *contents;

	alpha_path = g_build_filename(g_get_current_dir(), ALPHA_MODULE,
				      NULL);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	test_vis_server_start(&server, session);
	g_setenv("DISPLAY", display_name, TRUE);
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	vis_host_lifecycle_init(session);

	g_assert_true(vis_host_lifecycle_enable(alpha_path, NULL));
	wait_for_window_state(display, "Alpha fixture", TRUE);
	g_assert_true(vis_host_lifecycle_disable(alpha_path));
	g_assert_true(vis_host_lifecycle_enable(alpha_path, NULL));
	g_assert_true(vis_host_lifecycle_enabled(alpha_path));

	/* Let the old host exit and its child watch run; the new host
	 * keeps ownership, the window and the persisted set. */
	deadline = g_get_monotonic_time() + 600 * G_TIME_SPAN_MILLISECOND;
	while (g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		g_usleep(10000);
	}
	g_assert_true(vis_host_lifecycle_enabled(alpha_path));
	wait_for_window_state(display, "Alpha fixture", TRUE);
	contents = config_contents();
	g_assert_nonnull(contents);
	g_assert_nonnull(strstr(contents,
				"enabled_vis_host_plugins=libalpha.so"));
	g_free(contents);

	vis_host_lifecycle_shutdown();
	test_vis_server_stop(&server);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	g_free(alpha_path);
	g_free(display_name);
	test_terminate_child(xvfb);
}

static void test_lifecycle_notifications(void)
{
	TestVisServer server;
	gint session = 7000 + (gint) (getpid() % 1000);
	gchar *display_name = NULL;
	gchar *alpha_path;
	gchar *zulu_path;
	Display *display;
	GPid xvfb = 0;

	alpha_path = g_build_filename(g_get_current_dir(), ALPHA_MODULE,
				      NULL);
	zulu_path = g_build_filename(g_get_current_dir(), ZULU_MODULE,
				     NULL);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	test_vis_server_start(&server, session);
	g_setenv("DISPLAY", display_name, TRUE);
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	vis_host_lifecycle_init(session);
	reset_changes();
	vis_host_lifecycle_set_change_func(lifecycle_changed);

	g_assert_true(vis_host_lifecycle_enable(alpha_path, NULL));
	g_assert_cmpint(change_calls, ==, 1);
	g_assert_cmpstr(change_path, ==, alpha_path);
	g_assert_true(change_enabled);
	g_assert_true(vis_host_lifecycle_disable(alpha_path));
	g_assert_cmpint(change_calls, ==, 2);
	g_assert_cmpstr(change_path, ==, alpha_path);
	g_assert_false(change_enabled);

	g_assert_true(vis_host_lifecycle_enable(zulu_path, NULL));
	g_assert_cmpint(change_calls, ==, 3);
	g_assert_cmpstr(change_path, ==, zulu_path);
	g_assert_true(change_enabled);
	test_vis_server_stop(&server);
	wait_until_disabled(zulu_path);
	g_assert_cmpint(change_calls, ==, 4);
	g_assert_cmpstr(change_path, ==, zulu_path);
	g_assert_false(change_enabled);

	test_vis_server_start(&server, session);
	g_assert_true(vis_host_lifecycle_enable(alpha_path, NULL));
	g_assert_cmpint(change_calls, ==, 5);
	g_assert_true(change_enabled);
	reset_changes();
	vis_host_lifecycle_shutdown();
	g_assert_cmpint(change_calls, ==, 0);
	vis_host_lifecycle_set_change_func(NULL);
	reset_changes();
	test_vis_server_stop(&server);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	g_free(zulu_path);
	g_free(alpha_path);
	g_free(display_name);
	test_terminate_child(xvfb);
}

int main(int argc, char **argv)
{
	gint result;
	gchar *config_dir;

	scratch_home = g_dir_make_tmp("xmms-vis-toggle-XXXXXX", NULL);
	g_assert_nonnull(scratch_home);
	g_setenv("HOME", scratch_home, TRUE);
	config_dir = g_build_filename(scratch_home, ".xmms", NULL);
	g_mkdir_with_parents(config_dir, 0700);
	g_free(config_dir);
	config_path = g_build_filename(scratch_home, ".xmms", "config",
				       NULL);

	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/vis-host-toggle/toggle-lifecycle",
			test_toggle_launches_and_closes_windows);
	g_test_add_func("/vis-host-toggle/rapid-toggle-keeps-new-host",
			test_rapid_toggle_keeps_new_host);
	g_test_add_func("/vis-host-toggle/lifecycle-notifications",
			test_lifecycle_notifications);

	result = g_test_run();
	g_free(config_path);
	test_remove_tree(scratch_home);
	g_free(scratch_home);
	return result;
}
