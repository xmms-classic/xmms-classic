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

static gboolean scale1_layout_ok_at(const Box b[4], gint scale)
{
	gint main_bottom = b[S_MAIN].y + b[S_MAIN].height;
	gint eq_bottom = b[S_EQ].y + b[S_EQ].height;

	return b[S_MAIN].width == 275 * scale &&
		b[S_MAIN].height == 116 * scale &&
		b[S_EQ].width == 275 * scale &&
		b[S_EQ].height == 116 * scale &&
		b[S_CVR].width == 275 * scale &&
		b[S_CVR].height == 232 * scale &&
		b[S_PL].width == 550 * scale &&
		b[S_PL].height == 232 * scale &&
		b[S_EQ].x == b[S_MAIN].x && b[S_EQ].y == main_bottom &&
		b[S_PL].x == b[S_MAIN].x && b[S_PL].y == eq_bottom &&
		b[S_CVR].x == b[S_MAIN].x + b[S_MAIN].width &&
		b[S_CVR].y == b[S_MAIN].y &&
		b[S_CVR].x + b[S_CVR].width == b[S_PL].x + b[S_PL].width &&
		b[S_CVR].y + b[S_CVR].height == b[S_PL].y;
}

static gboolean scale1_layout_ok(const Box b[4])
{
	return scale1_layout_ok_at(b, 1);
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

static gboolean scale_poll_at(Display *d, const Window wins[4], Box out[4],
			      gint scale)
{
	Box prev[4] = { 0 }, last[4] = { 0 };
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
			else
				last[i] = cur[i];
		}
		if (ok && scale1_layout_ok_at(cur, scale))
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
		g_test_message("scale %d window %u last box (%d,%d %dx%d)",
			       scale, attempt, last[attempt].x, last[attempt].y,
			       last[attempt].width, last[attempt].height);
	return FALSE;
}

static gboolean scale1_poll(Display *d, const Window wins[4], Box out[4])
{
	return scale_poll_at(d, wins, out, 1);
}

static gboolean scale1_find_windows(Display *d, Window wins[4])
{
	guint i;

	for (i = 0; i < 4; i++)
	{
		wins[i] = test_wait_for_window_attempts(d, scale1_titles[i], 250);
		if (wins[i] == None)
			return FALSE;
	}
	return TRUE;
}

static GPid scale1_spawn(const gchar *home)
{
	const gchar *arguments[] = { (const gchar *) XMMS_BINARY, NULL };
	gchar **environment;
	GPid child = 0;

	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", home, TRUE);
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
	gboolean exited = FALSE, normal_exit;
	gint code;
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
	normal_exit = WIFEXITED(status);
	code = normal_exit ? WEXITSTATUS(status) : -1;
	g_assert_true(exited);
	g_assert_true(normal_exit);
	g_assert_cmpint(code, ==, 0);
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

static gboolean scale1_saved_matches(const gchar *path, const Box b[4])
{
	ConfigFile *file = xmms_cfg_open_file((gchar *) path);
	gboolean flag = FALSE, ok = FALSE;
	gint v = 0;

	if (!file)
		return FALSE;
	if (xmms_cfg_read_boolean(file, CVR_DEFAULT_SECTION,
				  CVR_DEFAULT_MARKER_KEY, &flag) && flag &&
	    xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_width", &v) &&
	    v == 275 &&
	    xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_height", &v) &&
	    v == 232 &&
	    xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_x", &v) &&
	    v == b[S_CVR].x &&
	    xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_y", &v) &&
	    v == b[S_CVR].y &&
	    xmms_cfg_read_int(file, "xmms", "player_x", &v) &&
	    v == b[S_MAIN].x &&
	    xmms_cfg_read_int(file, "xmms", "player_y", &v) &&
	    v == b[S_MAIN].y &&
	    xmms_cfg_read_int(file, "xmms", "window_scale", &v) && v == 1 &&
	    xmms_cfg_read_boolean(file, "xmms", "skin_enlarge", &flag))
		ok = !flag;
	xmms_cfg_free(file);
	return ok;
}

static void scale1_dump_config(const gchar *path)
{
	gchar *contents = NULL;
	gboolean read = g_file_get_contents(path, &contents, NULL, NULL);

	g_test_message("config path: %s readable=%d\n%s", path, read,
		       read ? contents : "");
	g_free(contents);
}

static gboolean scale1_saved_ok(const gchar *home, const Box b[4])
{
	gchar *path = g_build_filename(home, ".xmms", "config", NULL);
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	gboolean ok = FALSE;

	while (!(ok = scale1_saved_matches(path, b)) &&
	       g_get_monotonic_time() < deadline)
		g_usleep(20000);
	if (!ok)
		scale1_dump_config(path);
	g_free(path);
	return ok;
}

static void test_fresh_scale1_seams_and_relaunch(void)
{
	gchar *home = g_dir_make_tmp("xmms-cvr-layout-s1-XXXXXX", NULL);
	Display *display = XOpenDisplay(g_getenv("DISPLAY"));
	gchar *saved_rdb, *dpi_text = g_strdup("Xft.dpi: 96\n");
	Window wins[4];
	Box boxes[4] = { 0 }, relaunch[4] = { 0 };
	gboolean found1, ok1, saved1, found2, ok2, same2;
	GPid child;

	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	saved_rdb = test_read_resource_manager(display);
	test_write_resource_manager(display, dpi_text);

	child = scale1_spawn(home);
	found1 = scale1_find_windows(display, wins);
	{
		Box initial[4] = { 0 };
		gboolean ready = found1 &&
			scale_poll_at(display, wins, initial, 2);

		if (ready)
			scale1_send_ctrl_d(display, wins[S_MAIN]);
		found1 = found1 && ready;
	}
	ok1 = found1 && scale1_poll(display, wins, boxes);
	scale1_quit(child);
	saved1 = scale1_saved_ok(home, boxes);

	child = scale1_spawn(home);
	found2 = scale1_find_windows(display, wins);
	ok2 = found2 && scale1_poll(display, wins, relaunch);
	scale1_quit(child);
	same2 = scale1_same(boxes, relaunch);

	test_write_resource_manager(display, saved_rdb);
	g_free(saved_rdb);
	g_free(dpi_text);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(home);
	g_free(home);

	g_assert_true(found1 && ok1 && saved1);
	g_assert_true(found2 && ok2 && same2);
}

void cvr_layout_add_scale1_case(void)
{
	g_test_add_func("/cvr-default-layout-e2e/fresh-scale1-seams-and-relaunch",
			test_fresh_scale1_seams_and_relaunch);
}
