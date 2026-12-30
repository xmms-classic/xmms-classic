/* Xvfb XTest regression tests for CoverViewerXP grip resize.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <fcntl.h>
#include <glib.h>
#include <signal.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

#include "libxmms/xmmsctrl.h"
#include "test-spawn-common.h"
#include "ui-case-set.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

#define WAIT_ATTEMPTS 250
#define WAIT_DELAY_US 20000

#define SEEDED_CONFIG \
	"[xmms]\n" \
	"enabled_gplugins=libcoverviewerxp.so\n" \
	"player_x=30\n" \
	"player_y=30\n" \
	"equalizer_x=30\n" \
	"equalizer_y=146\n" \
	"playlist_x=30\n" \
	"playlist_y=262\n" \
	"playlist_width=300\n" \
	"playlist_height=232\n" \
	"playlist_visible=TRUE\n" \
	"equalizer_visible=TRUE\n" \
	"skin_scale=1.0\n" \
	"skin_autoscale=FALSE\n" \
	"skin_enlarge=FALSE\n" \
	"window_scale=1\n" \
	"[coverviewerxp]\n" \
	"window_x=700\n" \
	"window_y=300\n" \
	"window_width=275\n" \
	"window_height=230\n" \
	"skinned=TRUE\n" \
	"fullscreen=FALSE\n"

static gchar *socket_tmp_dir;

typedef struct
{
	GPid child;
	Display *display;
	Window main_win;
	Window cvr_win;
	gchar *runtime_dir;
	gchar *log_path;
} PlayerInstance;

static void move_pointer(Display *display, gint x, gint y)
{
	XTestFakeMotionEvent(display, -1, x, y, CurrentTime);
	XSync(display, False);
}

static void button_event(Display *display, gboolean press)
{
	XTestFakeButtonEvent(display, Button1, press, CurrentTime);
	XSync(display, False);
}

static gboolean window_size_is(Display *display, Window window, gint w, gint h)
{
	XWindowAttributes attr;

	if (!XGetWindowAttributes(display, window, &attr))
		return FALSE;
	return attr.width == w && attr.height == h;
}

static gboolean wait_for_size(Display *display, Window window, gint w, gint h,
			      guint timeout_ms)
{
	guint elapsed = 0;

	while (elapsed <= timeout_ms)
	{
		if (window_size_is(display, window, w, h))
			return TRUE;
		g_usleep(20000);
		elapsed += 20;
	}
	return window_size_is(display, window, w, h);
}

static void current_size(Display *display, Window window, gint *w, gint *h)
{
	XWindowAttributes attr;

	memset(&attr, 0, sizeof(attr));
	XGetWindowAttributes(display, window, &attr);
	*w = attr.width;
	*h = attr.height;
}

static gboolean wait_for_stable_initial_size(Display *display, Window window)
{
	guint attempt;

	for (attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		if (window_size_is(display, window, 275, 230))
		{
			g_usleep(400000);
			return window_size_is(display, window, 275, 230);
		}
		g_usleep(WAIT_DELAY_US);
	}
	return FALSE;
}

static void clean_quit(PlayerInstance *inst)
{
	guint attempt;

	if (inst->child == 0)
		return;
	xmms_remote_quit(0);
	for (attempt = 0; attempt < 300; attempt++)
	{
		int status = 0;

		if (waitpid(inst->child, &status, WNOHANG) == inst->child)
		{
			g_spawn_close_pid(inst->child);
			inst->child = 0;
			return;
		}
		g_usleep(20000);
	}
	test_terminate_child(inst->child);
	inst->child = 0;
}

static void player_instance_finish(PlayerInstance *inst)
{
	if (inst->child != 0)
		test_terminate_child(inst->child);
	if (inst->display)
	{
		XSync(inst->display, False);
		XCloseDisplay(inst->display);
	}
	test_remove_tree(inst->runtime_dir);
	g_free(inst->runtime_dir);
	g_free(inst->log_path);
	memset(inst, 0, sizeof(*inst));
}

static void instance_child_setup(gpointer data)
{
	gint fd = GPOINTER_TO_INT(data);

	prctl(PR_SET_PDEATHSIG, SIGKILL);
	dup2(fd, STDOUT_FILENO);
	dup2(fd, STDERR_FILENO);
	if (fd > STDERR_FILENO)
		close(fd);
}

static void start_player(PlayerInstance *inst)
{
	const gchar *args[] = { XMMS_BINARY, NULL };
	gchar *user_dir;
	gchar **env;
	gint log_fd;

	memset(inst, 0, sizeof(*inst));
	inst->runtime_dir = g_dir_make_tmp("cvr-resize-e2e-XXXXXX", NULL);
	g_assert_nonnull(inst->runtime_dir);
	test_write_config(inst->runtime_dir, SEEDED_CONFIG);
	user_dir = g_build_filename(inst->runtime_dir, ".xmms", NULL);
	inst->log_path = g_build_filename(inst->runtime_dir, "player.log", NULL);

	log_fd = open(inst->log_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
	g_assert_cmpint(log_fd, >=, 0);

	g_autofree gchar *trace = g_build_filename(inst->runtime_dir, "trace", NULL);
	env = g_get_environ();
	env = g_environ_setenv(env, "XMMS_TRACE", "1", TRUE);
	env = g_environ_setenv(env, "XMMS_TRACE_FILE", trace, TRUE);
	env = g_environ_setenv(env, "DISPLAY", g_getenv("DISPLAY"), TRUE);
	env = g_environ_setenv(env, "GDK_BACKEND", "x11", TRUE);
	env = g_environ_setenv(env, "GSK_RENDERER", "cairo", TRUE);
	env = g_environ_setenv(env, "GDK_DEBUG", "no-portals", TRUE);
	env = g_environ_setenv(env, "GTK_USE_PORTAL", "0", TRUE);
	env = g_environ_setenv(env, "HOME", inst->runtime_dir, TRUE);
	env = g_environ_setenv(env, "TMPDIR", socket_tmp_dir, TRUE);
	env = g_environ_setenv(env, "XMMS_USER_DIR", user_dir, TRUE);
	env = g_environ_unsetenv(env, "WAYLAND_DISPLAY");
	env = g_environ_unsetenv(env, "XMMS_SOCKET_ABSTRACT");
	env = g_environ_unsetenv(env, "G_DEBUG");

	test_spawn_with_env(args, env, instance_child_setup,
			    GINT_TO_POINTER(log_fd), &inst->child);
	close(log_fd);
	g_strfreev(env);
	g_free(user_dir);

	inst->display = XOpenDisplay(g_getenv("DISPLAY"));
	g_assert_nonnull(inst->display);
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();

	inst->main_win = test_wait_for_window_attempts(inst->display, "XMMS",
						     WAIT_ATTEMPTS);
	inst->cvr_win = test_wait_for_window_attempts(inst->display,
						    "CoverViewerXP",
						    WAIT_ATTEMPTS);
	g_assert_cmpuint(inst->main_win, !=, None);
	g_assert_cmpuint(inst->cvr_win, !=, None);
	g_assert_true(wait_for_stable_initial_size(inst->display,
						   inst->cvr_win));

	/* Ensure no stale button state leaks between scenarios. */
	button_event(inst->display, FALSE);
	g_usleep(100000);
}

static guint count_throttle_warnings(const gchar *log_path)
{
	gchar *contents = NULL;
	const gchar *p;
	guint count = 0;

	if (!g_file_get_contents(log_path, &contents, NULL, NULL))
		return 0;
	for (p = contents; (p = strstr(p, "gdk_frame_timings_throttling_hint")) != NULL;
	     p++)
		count++;
	g_free(contents);
	return count;
}

static void dump_log(const gchar *label, const gchar *log_path)
{
	gchar *contents = NULL;

	if (g_file_get_contents(log_path, &contents, NULL, NULL))
	{
		g_test_message("%s:\n%s", label, contents);
		g_free(contents);
	}
}

static void test_live_stepped_drag_no_throttle_warnings(void)
{
	PlayerInstance inst;
	gint wx, wy;
	Window child;
	guint warnings;
	gchar *config_path, *config_text = NULL;
	gboolean got_config;
	int gx, gy;

	start_player(&inst);
	{
		XWindowAttributes attr;
		gint x, y;
		XGetWindowAttributes(inst.display, inst.cvr_win, &attr);
		XTranslateCoordinates(inst.display, inst.cvr_win, attr.root, 0, 0,
				      &x, &y, &child);
		wx = x;
		wy = y;
	}
	gx = wx + 275 - 7;
	gy = wy + 230 - 7;
	move_pointer(inst.display, gx, gy);
	g_usleep(60000);
	button_event(inst.display, TRUE);
	g_usleep(60000);

	/* One exact step inside the grip drag must apply before release. */
	move_pointer(inst.display, gx + 25, gy + 29);
	g_assert_true(wait_for_size(inst.display, inst.cvr_win, 300, 259, 3000));

	/* Many stepped motion updates across the main loop. */
	gint steps = ui_case_set_representative() ? 16 : 160;

	for (gint i = 0; i < steps; i++)
	{
		gint dx = 30 + (i % 20) * 2;
		gint dy = 35 + (i % 12) * 3;
		move_pointer(inst.display, gx + dx, gy + dy);
		g_usleep(12000);
	}

	/* Final stepped target: 250 + 3*25 = 325, 230 + 2*29 = 288. */
	move_pointer(inst.display, gx + 50, gy + 58);
	g_assert_true(wait_for_size(inst.display, inst.cvr_win, 325, 288, 3000));
	button_event(inst.display, FALSE);
	g_usleep(250000);
	g_assert_true(window_size_is(inst.display, inst.cvr_win, 325, 288));
	g_assert_cmpint(test_unexpected_x_error, ==, 0);

	clean_quit(&inst);
	g_autofree gchar *trace = g_build_filename(inst.runtime_dir, "trace", NULL);
	g_autofree gchar *text = NULL;

	gboolean loaded = g_file_get_contents(trace, &text, NULL, NULL);
	g_assert_true(loaded);
	g_assert_null(strstr(text, "cover.ipc"));
	g_assert_nonnull(strstr(text, "role=cover kind=motion"));
	g_assert_nonnull(strstr(text, "input.dispatch"));
	g_assert_nonnull(strstr(text, "cover.motion.end"));
	g_assert_nonnull(strstr(text, "input.draw\",\"detail\":\"cover"));
	g_assert_nonnull(strstr(text, "input.paint\",\"detail\":\"cover"));
	config_path = g_build_filename(inst.runtime_dir, ".xmms", "config", NULL);
	got_config = g_file_get_contents(config_path, &config_text, NULL, NULL);
	g_assert_true(got_config);
	g_assert_nonnull(strstr(config_text, "window_width=325"));
	g_assert_nonnull(strstr(config_text, "window_height=288"));
	g_free(config_text);
	g_free(config_path);

	warnings = count_throttle_warnings(inst.log_path);
	if (warnings > 0)
		dump_log("player stderr/stdout", inst.log_path);
	g_assert_cmpuint(warnings, ==, 0);

	player_instance_finish(&inst);
}

static void test_outside_release_stops_resize(void)
{
	PlayerInstance inst;
	XWindowAttributes attr;
	gint wx, wy, outside_x, outside_y, w_before, h_before, w_after, h_after;
	Window child;

	start_player(&inst);
	XGetWindowAttributes(inst.display, inst.cvr_win, &attr);
	XTranslateCoordinates(inst.display, inst.cvr_win, attr.root, 0, 0,
			      &wx, &wy, &child);

	/* Drag inside one step (pointer remains inside grown window). */
	move_pointer(inst.display, wx + 275 - 7, wy + 230 - 7);
	g_usleep(60000);
	button_event(inst.display, TRUE);
	g_usleep(60000);
	move_pointer(inst.display, wx + 275 - 7 + 25, wy + 230 - 7 + 29);
	g_assert_true(wait_for_size(inst.display, inst.cvr_win, 300, 259, 3000));

	/* Leave window and release outside on empty root area. */
	outside_x = wx - 120;
	outside_y = wy - 80;
	move_pointer(inst.display, outside_x, outside_y);
	g_usleep(150000);
	button_event(inst.display, FALSE);
	g_usleep(200000);
	current_size(inst.display, inst.cvr_win, &w_before, &h_before);

	/* Non-drag motion inside must never resize afterward. */
	for (gint i = 0; i < 6; i++)
	{
		gint ix = wx + 30 + i * 25;
		gint iy = wy + 30 + i * 20;

		move_pointer(inst.display, ix, iy);
		g_usleep(80000);
		g_assert_true(window_size_is(inst.display, inst.cvr_win,
					    w_before, h_before));
	}
	current_size(inst.display, inst.cvr_win, &w_after, &h_after);
	g_assert_cmpint(w_after, ==, w_before);
	g_assert_cmpint(h_after, ==, h_before);

	/* A fresh grip press on the (possibly moved) grip still resizes. */
	move_pointer(inst.display, wx + w_after - 7, wy + h_after - 7);
	g_usleep(60000);
	button_event(inst.display, TRUE);
	g_usleep(60000);
	move_pointer(inst.display, wx + w_after - 7 + 25, wy + h_after - 7 + 29);
	g_assert_true(wait_for_size(inst.display, inst.cvr_win, w_after + 25,
				    h_after + 29, 3000));
	button_event(inst.display, FALSE);
	g_usleep(150000);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);

	clean_quit(&inst);
	g_assert_cmpuint(count_throttle_warnings(inst.log_path), ==, 0);
	player_instance_finish(&inst);
}

int main(int argc, char **argv)
{
	int result;

	g_test_init(&argc, &argv, NULL);
	g_test_message("ui-case-set=%s", ui_case_set_name());
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	socket_tmp_dir = g_dir_make_tmp("cvr-resize-sock-XXXXXX", NULL);
	g_assert_nonnull(socket_tmp_dir);
	g_setenv("TMPDIR", socket_tmp_dir, TRUE);
	(void) g_get_tmp_dir();

	g_test_add_func("/coverviewerxp-resize/live-stepped-drag-no-throttle-warnings",
			test_live_stepped_drag_no_throttle_warnings);
	g_test_add_func("/coverviewerxp-resize/outside-release-stops-resize",
			test_outside_release_stops_resize);

	result = g_test_run();
	test_remove_tree(socket_tmp_dir);
	g_free(socket_tmp_dir);
	return result;
}
