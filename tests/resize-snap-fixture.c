/* Shared Xvfb player fixture for resize snapping tests.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "resize-snap-fixture.h"

#include <X11/extensions/XTest.h>
#include <string.h>

#include "test-spawn-common.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

#define FIXTURE_ATTEMPTS 250
#define FIXTURE_WAIT_US 20000

static gboolean box_is(const TestWindowBox *box, const TestWindowBox *expect)
{
	return box->x == expect->x && box->y == expect->y &&
	       box->width == expect->width && box->height == expect->height;
}

void snap_fixture_start(SnapFixture *f, const gchar *config,
			gboolean with_cvr)
{
	const gchar *arguments[] = { XMMS_BINARY, NULL };
	gchar *user_dir;
	gchar **env;

	memset(f, 0, sizeof(*f));
	f->runtime_dir = g_dir_make_tmp("xmms-resize-snap-XXXXXX", NULL);
	g_assert_nonnull(f->runtime_dir);
	test_write_config(f->runtime_dir, config);
	user_dir = g_build_filename(f->runtime_dir, ".xmms", NULL);
	env = g_get_environ();
	env = g_environ_setenv(env, "HOME", f->runtime_dir, TRUE);
	env = g_environ_setenv(env, "TMPDIR", f->runtime_dir, TRUE);
	env = g_environ_setenv(env, "XMMS_USER_DIR", user_dir, TRUE);
	env = g_environ_setenv(env, "GDK_BACKEND", "x11", TRUE);
	env = g_environ_setenv(env, "GSK_RENDERER", "cairo", TRUE);
	env = g_environ_setenv(env, "GDK_DEBUG", "no-portals", TRUE);
	env = g_environ_setenv(env, "GTK_USE_PORTAL", "0", TRUE);
	env = g_environ_unsetenv(env, "WAYLAND_DISPLAY");
	env = g_environ_unsetenv(env, "XMMS_SOCKET_ABSTRACT");
	test_spawn_with_env(arguments, env, NULL, NULL, &f->child);
	g_strfreev(env);
	g_free(user_dir);

	f->display = XOpenDisplay(g_getenv("DISPLAY"));
	g_assert_nonnull(f->display);
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	f->main_win = test_wait_for_window_attempts(f->display, "XMMS",
						    FIXTURE_ATTEMPTS);
	f->eq_win = test_wait_for_window_attempts(f->display,
						  "XMMS Equalizer",
						  FIXTURE_ATTEMPTS);
	g_assert_cmpuint(f->main_win, !=, None);
	g_assert_cmpuint(f->eq_win, !=, None);
	if (strstr(config, "playlist_visible=TRUE"))
	{
		f->playlist_win = test_wait_for_window_attempts(
			f->display, "XMMS Playlist", FIXTURE_ATTEMPTS);
		g_assert_cmpuint(f->playlist_win, !=, None);
	}
	if (with_cvr)
	{
		f->cvr_win = test_wait_for_window_attempts(f->display,
							   "CoverViewerXP",
							   FIXTURE_ATTEMPTS);
		g_assert_cmpuint(f->cvr_win, !=, None);
	}
	snap_fixture_button(f->display, FALSE);
	g_usleep(100000);
}

void snap_fixture_stop(SnapFixture *f)
{
	test_terminate_child_attempts(f->child, FIXTURE_ATTEMPTS,
				      FIXTURE_WAIT_US);
	XCloseDisplay(f->display);
	test_remove_tree(f->runtime_dir);
	g_free(f->runtime_dir);
	memset(f, 0, sizeof(*f));
}

void snap_fixture_measure(Display *display, Window window,
			  TestWindowBox *box)
{
	gint attempt;

	for (attempt = 0; attempt < FIXTURE_ATTEMPTS; attempt++)
	{
		if (test_measure_root_box(display, window, box))
			return;
		g_usleep(FIXTURE_WAIT_US);
	}
	g_assert_not_reached();
}

void snap_fixture_wait_box(Display *display, Window window,
			   const TestWindowBox *expect, guint timeout_ms)
{
	TestWindowBox box;
	guint elapsed = 0;

	while (elapsed <= timeout_ms)
	{
		if (test_measure_root_box(display, window, &box) &&
		    box_is(&box, expect))
			return;
		g_usleep(FIXTURE_WAIT_US);
		elapsed += 20;
	}
	if (test_measure_root_box(display, window, &box))
		g_test_message("window box: x=%d y=%d w=%d h=%d; "
			       "expect x=%d y=%d w=%d h=%d",
			       box.x, box.y, box.width, box.height,
			       expect->x, expect->y, expect->width,
			       expect->height);
	g_assert_true(test_measure_root_box(display, window, &box) &&
		      box_is(&box, expect));
}

void snap_fixture_pointer(Display *display, gint x, gint y)
{
	XTestFakeMotionEvent(display, -1, x, y, CurrentTime);
	XSync(display, False);
}

void snap_fixture_button(Display *display, gboolean press)
{
	XTestFakeButtonEvent(display, Button1, press, CurrentTime);
	XSync(display, False);
}

void snap_fixture_press(Display *display, gint x, gint y)
{
	snap_fixture_pointer(display, x, y);
	g_usleep(60000);
	snap_fixture_button(display, TRUE);
	g_usleep(60000);
}

void snap_fixture_drag_to(Display *display, gint x, gint y)
{
	snap_fixture_pointer(display, x, y);
	g_usleep(120000);
}

void snap_fixture_release(Display *display)
{
	snap_fixture_button(display, FALSE);
	g_usleep(120000);
}
