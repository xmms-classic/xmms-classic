/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 The XMMS Classic Authors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

#include <glib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>

#include "test-spawn-common.h"
#include "../libxmms/configfile.h"
#include "../libxmms/xmmsctrl.h"
#include "../xmms/cvr_default.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

typedef struct
{
	gint x, y, width, height;
} Box;

enum { S_MAIN, S_EQ, S_CVR, S_PL };

static const gchar *const scale1_titles[4] = {
	"XMMS", "XMMS Equalizer", "CoverViewerXP", "XMMS Playlist"
};

static gboolean scale1_measure(Display *d, Window w, Box *b)
{
	XWindowAttributes attrs;
	Window root = DefaultRootWindow(d), child;
	int x, y;

	if (w == None || !XGetWindowAttributes(d, w, &attrs) ||
	    attrs.map_state != IsViewable ||
	    !XTranslateCoordinates(d, w, root, 0, 0, &x, &y, &child))
		return FALSE;
	*b = (Box) { x, y, attrs.width, attrs.height };
	return b->width > 0 && b->height > 0;
}

static gboolean scale1_layout_ok(const Box b[4])
{
	gint main_bottom = b[S_MAIN].y + b[S_MAIN].height;
	gint eq_bottom = b[S_EQ].y + b[S_EQ].height;

	return b[S_MAIN].width == 275 && b[S_MAIN].height == 116 &&
		b[S_EQ].width == 275 && b[S_EQ].height == 116 &&
		b[S_CVR].width == 275 && b[S_CVR].height == 232 &&
		b[S_PL].width == 550 && b[S_PL].height == 232 &&
		b[S_EQ].x == b[S_MAIN].x && b[S_EQ].y == main_bottom &&
		b[S_PL].x == b[S_MAIN].x && b[S_PL].y == eq_bottom &&
		b[S_CVR].x == b[S_MAIN].x + b[S_MAIN].width &&
		b[S_CVR].y == b[S_MAIN].y &&
		b[S_CVR].x + b[S_CVR].width == b[S_PL].x + b[S_PL].width &&
		b[S_CVR].y + b[S_CVR].height == b[S_PL].y;
}

static gboolean scale1_same(const Box a[4], const Box b[4])
{
	guint i;

	for (i = 0; i < 4; i++)
	{
		if (a[i].x != b[i].x || a[i].y != b[i].y ||
		    a[i].width != b[i].width || a[i].height != b[i].height)
			return FALSE;
	}
	return TRUE;
}

static gboolean scale1_poll(Display *d, const Window wins[4], Box out[4])
{
	Box prev[4] = { 0 };
	gint stable = 0, attempt;

	for (attempt = 0; attempt < 600; attempt++)
	{
		Box cur[4];
		gboolean ok = TRUE;
		guint i;

		for (i = 0; i < 4; i++)
		{
			if (!scale1_measure(d, wins[i], &cur[i]))
				ok = FALSE;
		}
		if (ok && scale1_layout_ok(cur))
		{
			stable = (stable > 0 && scale1_same(cur, prev)) ?
				stable + 1 : 1;
			memcpy(prev, cur, sizeof(prev));
			if (stable >= 10)
			{
				memcpy(out, cur, sizeof(cur));
				return TRUE;
			}
		}
		else
			stable = 0;
		g_usleep(20000);
	}
	for (attempt = 0; attempt < 4; attempt++)
		g_test_message("scale1 window %u last box (%d,%d %dx%d)", attempt,
			       prev[attempt].x, prev[attempt].y,
			       prev[attempt].width, prev[attempt].height);
	return FALSE;
}

static GPid scale1_spawn(const gchar *home, const gchar *display_name)
{
	const gchar *arguments[] = { (const gchar *) XMMS_BINARY, NULL };
	gchar **environment;
	GPid child = 0;

	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", home, TRUE);
	environment = g_environ_setenv(environment, "DISPLAY", display_name, TRUE);
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11", TRUE);
	environment = g_environ_setenv(environment, "GSK_RENDERER", "cairo", TRUE);
	environment = g_environ_unsetenv(environment, "WAYLAND_DISPLAY");
	environment = g_environ_unsetenv(environment, "XMMS_USER_DIR");
	environment = g_environ_unsetenv(environment, "XMMS_SOCKET_ABSTRACT");
	environment = g_environ_unsetenv(environment, "GDK_SCALE");
	test_spawn_with_env(arguments, environment, NULL, NULL, &child);
	g_strfreev(environment);
	return child;
}

static void scale1_quit(GPid child)
{
	gint status = 0;
	gboolean exited = FALSE;
	guint i;

	g_assert_true(xmms_remote_is_running(0));
	xmms_remote_quit(0);
	for (i = 0; i < 500; i++)
	{
		if (waitpid(child, &status, WNOHANG) == child)
		{
			exited = TRUE;
			break;
		}
		g_usleep(20000);
	}
	if (!exited)
		test_terminate_child_attempts(child, 100, 20000);
	g_spawn_close_pid(child);
	{
		gboolean normal_exit = WIFEXITED(status);
		gint code = normal_exit ? WEXITSTATUS(status) : -1;

		g_assert_true(exited);
		g_assert_true(normal_exit);
		g_assert_cmpint(code, ==, 0);
	}
}

static void scale1_send_ctrl_d(Display *d, Window main_w)
{
	KeyCode control = XKeysymToKeycode(d, XK_Control_L);
	KeyCode key_d = XKeysymToKeycode(d, XK_d);

	XSetInputFocus(d, main_w, RevertToParent, CurrentTime);
	XTestFakeKeyEvent(d, control, True, CurrentTime);
	XTestFakeKeyEvent(d, key_d, True, CurrentTime);
	XTestFakeKeyEvent(d, key_d, False, CurrentTime);
	XTestFakeKeyEvent(d, control, False, CurrentTime);
	XSync(d, False);
}

static void scale1_assert_saved(const gchar *home, const Box b[4])
{
	gchar *path = g_build_filename(home, ".xmms", "config", NULL);
	ConfigFile *file = xmms_cfg_open_file(path);
	gboolean flag = FALSE;
	gint v = 0;

	g_assert_nonnull(file);
	g_assert_true(xmms_cfg_read_boolean(file, CVR_DEFAULT_SECTION,
					    CVR_DEFAULT_MARKER_KEY, &flag));
	g_assert_true(flag);
	xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_width", &v);
	g_assert_cmpint(v, ==, 275);
	xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_height", &v);
	g_assert_cmpint(v, ==, 232);
	xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_x", &v);
	g_assert_cmpint(v, ==, b[S_CVR].x);
	xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_y", &v);
	g_assert_cmpint(v, ==, b[S_CVR].y);
	xmms_cfg_read_int(file, "xmms", "player_x", &v);
	g_assert_cmpint(v, ==, b[S_MAIN].x);
	xmms_cfg_read_int(file, "xmms", "player_y", &v);
	g_assert_cmpint(v, ==, b[S_MAIN].y);
	xmms_cfg_read_int(file, "xmms", "window_scale", &v);
	g_assert_cmpint(v, ==, 1);
	g_assert_true(xmms_cfg_read_boolean(file, "xmms", "skin_enlarge", &flag));
	g_assert_false(flag);
	xmms_cfg_free(file);
	g_free(path);
}

static void test_fresh_scale1_seams_and_relaunch(void)
{
	gchar *home = g_dir_make_tmp("xmms-cvr-layout-s1-XXXXXX", NULL);
	gchar *xvfb_display = NULL;
	GPid xvfb_pid = 0, child;
	Display *display;
	Window wins[4];
	Box boxes[4], relaunch[4];
	guint i;

	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb_pid, &xvfb_display));
	display = XOpenDisplay(xvfb_display);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	test_write_resource_manager(display, "Xft.dpi: 96\n");

	child = scale1_spawn(home, xvfb_display);
	wins[S_MAIN] = test_wait_for_window_attempts(display, scale1_titles[S_MAIN],
						     250);
	g_assert_cmpuint(wins[S_MAIN], !=, None);
	scale1_send_ctrl_d(display, wins[S_MAIN]);
	for (i = 1; i < 4; i++)
	{
		wins[i] = test_wait_for_window_attempts(display, scale1_titles[i],
							250);
		g_assert_cmpuint(wins[i], !=, None);
	}
	g_assert_true(scale1_poll(display, wins, boxes));
	g_assert_true(scale1_layout_ok(boxes));
	g_assert_cmpint(boxes[S_MAIN].x, >=, 0);
	g_assert_cmpint(boxes[S_MAIN].y, >=, 0);
	scale1_assert_saved(home, boxes);
	scale1_quit(child);
	scale1_assert_saved(home, boxes);

	child = scale1_spawn(home, xvfb_display);
	for (i = 0; i < 4; i++)
	{
		wins[i] = test_wait_for_window_attempts(display, scale1_titles[i],
							250);
		g_assert_cmpuint(wins[i], !=, None);
	}
	g_assert_true(scale1_poll(display, wins, relaunch));
	g_assert_true(scale1_layout_ok(relaunch));
	scale1_quit(child);

	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_terminate_child(xvfb_pid);
	g_free(xvfb_display);
	test_remove_tree(home);
	g_free(home);
}

void cvr_layout_add_scale1_case(void)
{
	g_test_add_func("/cvr-default-layout-e2e/fresh-scale1-seams-and-relaunch",
			test_fresh_scale1_seams_and_relaunch);
}
