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

#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <glib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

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
}
Box;

enum { MAIN_IDX, EQ_IDX, CVR_IDX, PL_IDX };

static const gchar *titles[4] = {
	"XMMS", "XMMS Equalizer", "CoverViewerXP", "XMMS Playlist"
};

static gboolean measure(Display *display, Window window, Box *box)
{
	XWindowAttributes attrs;
	Window root = DefaultRootWindow(display), child;
	int x, y;

	if (window == None ||
	    !XGetWindowAttributes(display, window, &attrs) ||
	    attrs.map_state != IsViewable ||
	    !XTranslateCoordinates(display, window, root, 0, 0, &x, &y,
				   &child))
		return FALSE;
	*box = (Box) { x, y, attrs.width, attrs.height };
	return box->width > 0 && box->height > 0;
}

static void write_config(const gchar *home, const gchar *content)
{
	gchar *dir = g_build_filename(home, ".xmms", NULL);
	gchar *path = g_build_filename(dir, "config", NULL);
	gboolean written;

	g_assert_cmpint(g_mkdir_with_parents(dir, 0700), ==, 0);
	written = g_file_set_contents(path, content, -1, NULL);
	g_assert_true(written);
	g_free(path);
	g_free(dir);
}

static GPid spawn_player(const gchar *home)
{
	const gchar *arguments[] = { (const gchar *) XMMS_BINARY, NULL };
	gchar **environment;
	GPid child = 0;

	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", home, TRUE);
	environment = g_environ_unsetenv(environment, "WAYLAND_DISPLAY");
	environment = g_environ_unsetenv(environment, "XMMS_SOCKET_ABSTRACT");
	environment = g_environ_unsetenv(environment, "XMMS_USER_DIR");
	environment = g_environ_unsetenv(environment, "GDK_SCALE");
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11", TRUE);
	environment = g_environ_setenv(environment, "GSK_RENDERER", "cairo",
				       TRUE);
	test_spawn_with_env(arguments, environment, NULL, NULL, &child);
	g_strfreev(environment);
	return child;
}

static void quit_cleanly(GPid child)
{
	gint status = 0, i;
	gboolean exited = FALSE;

	test_set_phase("quit-player");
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
	g_assert_true(exited);
	{
		gboolean normal = WIFEXITED(status);
		gint code = normal ? WEXITSTATUS(status) : -1;

		g_assert_true(normal);
		g_assert_cmpint(code, ==, 0);
	}
}

static void wait_settled_boxes(Display *display, const Window wins[4],
			       Box out[4])
{
	Box prev[4] = { 0 };
	gint stable = 0, attempt;

	for (attempt = 0; attempt < 500; attempt++)
	{
		Box cur[4];
		gboolean ok = TRUE;
		gint i;

		for (i = 0; i < 4; i++)
			if (!measure(display, wins[i], &cur[i]))
				ok = FALSE;
		if (ok && stable > 0 &&
		    memcmp(prev, cur, sizeof (cur)) == 0)
			stable++;
		else if (ok)
			stable = 1;
		else
			stable = 0;
		memcpy(prev, cur, sizeof (cur));
		if (stable >= 8)
		{
			memcpy(out, cur, sizeof (cur));
			return;
		}
		g_usleep(20000);
	}
	g_assert_not_reached();
}

static void launch_windows(Display *display, const gchar *home,
			   Window wins[4], Box boxes[4], GPid *child)
{
	gint i;

	test_set_phase("launch/player");
	*child = spawn_player(home);
	test_set_phase("launch/wait-windows");
	for (i = 0; i < 4; i++)
	{
		wins[i] = test_wait_for_window_attempts(display, titles[i],
							250);
		g_assert_cmpuint(wins[i], !=, None);
	}
	test_set_phase("launch/settle-boxes");
	wait_settled_boxes(display, wins, boxes);
}

static void trigger_bring_into_view(Display *display, Window main_window)
{
	KeyCode control = XKeysymToKeycode(display, XK_Control_L);
	test_set_phase("bring-into-view");
	KeyCode shift = XKeysymToKeycode(display, XK_Shift_L);
	KeyCode b = XKeysymToKeycode(display, XK_B);

	XSetInputFocus(display, main_window, RevertToParent, CurrentTime);
	XTestFakeKeyEvent(display, control, True, CurrentTime);
	XTestFakeKeyEvent(display, shift, True, CurrentTime);
	XTestFakeKeyEvent(display, b, True, CurrentTime);
	XTestFakeKeyEvent(display, b, False, CurrentTime);
	XTestFakeKeyEvent(display, shift, False, CurrentTime);
	XTestFakeKeyEvent(display, control, False, CurrentTime);
	XSync(display, False);
	g_usleep(300000);
}

static void fake_motion(Display *display, gint x, gint y)
{
	XTestFakeMotionEvent(display, -1, x, y, CurrentTime);
	XSync(display, False);
}

static void fake_button(Display *display, gboolean press)
{
	XTestFakeButtonEvent(display, 1, press, CurrentTime);
	XSync(display, False);
}

static void wait_settled_box(Display *display, Window window, Box *out)
{
	Box prev = { 0 };
	gint stable = 0, attempt;

	for (attempt = 0; attempt < 500; attempt++)
	{
		Box cur;

		if (measure(display, window, &cur) && stable > 0 &&
		    memcmp(&prev, &cur, sizeof (cur)) == 0)
			stable++;
		else if (measure(display, window, &cur))
			stable = 1;
		else
			stable = 0;
		prev = cur;
		if (stable >= 8)
		{
			*out = cur;
			return;
		}
		g_usleep(20000);
	}
	g_assert_not_reached();
}

static void drag_from_to(Display *display, Window window, Box start,
			 gint grab_x, gint grab_y, gint to_x, gint to_y,
			 Box *result)
{
	test_set_phase("drag");
	fake_motion(display, start.x + grab_x, start.y + grab_y);
	fake_button(display, TRUE);
	g_usleep(100000);
	fake_motion(display, to_x, to_y);
	g_usleep(150000);
	fake_button(display, FALSE);
	wait_settled_box(display, window, result);
}

static gboolean read_int(const gchar *home, const gchar *section,
			 const gchar *key, gint *value)
{
	gchar *path = g_build_filename(home, ".xmms", "config", NULL);
	ConfigFile *file = xmms_cfg_open_file(path);
	gboolean result;

	g_assert_nonnull(file);
	result = xmms_cfg_read_int(file, (gchar *) section, (gchar *) key,
				   value);
	xmms_cfg_free(file);
	g_free(path);
	return result;
}

static void assert_config_equals(const gchar *home, const gchar *key,
				 gint expected)
{
	gint value = G_MININT;

	g_assert_true(read_int(home, "xmms", key, &value));
	g_assert_cmpint(value, ==, expected);
}

static const gchar *base_config =
	"[xmms]\n"
	"enabled_gplugins=libcoverviewerxp.so\n"
	"save_window_positions=TRUE\n"
	"snap_windows=FALSE\n"
	"player_x=20\nplayer_y=20\nplayer_visible=TRUE\n"
	"equalizer_x=20\nequalizer_y=136\nequalizer_visible=TRUE\n"
	"playlist_x=600\nplaylist_y=200\n"
	"playlist_width=400\nplaylist_height=260\n"
	"playlist_visible=TRUE\n"
	"skin_scale=1.0\nskin_autoscale=FALSE\n"
	"skin_enlarge=FALSE\nwindow_scale=1\n"
	"[coverviewerxp]\n"
	"coverviewerxp_default_applied=TRUE\n"
	"window_x=900\nwindow_y=500\n"
	"window_width=240\nwindow_height=250\n";

static void test_offscreen_drag_recovers_only_on_command_and_survives(void)
{
	gchar *home = g_dir_make_tmp("xmms-recovery-drag-XXXXXX", NULL);
	Display *display;
	Window wins[4];
	Box boxes[4], dragged;
	GPid child;
	gint screen_w, before_x, recovery_x;

	test_set_phase("offscreen-drag/display");
	display = XOpenDisplay(g_getenv("DISPLAY"));

	g_assert_nonnull(home);
	g_assert_nonnull(display);
	test_set_phase("offscreen-drag/config");
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	screen_w = DisplayWidth(display, DefaultScreen(display));
	write_config(home, base_config);
	launch_windows(display, home, wins, boxes, &child);
	before_x = boxes[PL_IDX].x;
	drag_from_to(display, wins[PL_IDX], boxes[PL_IDX], 20, 6,
		     screen_w - 1, boxes[PL_IDX].y + 6, &dragged);
	g_assert_cmpint(dragged.x, >, screen_w - 32);
	g_assert_cmpint(dragged.width, ==, 400);
	g_usleep(500000);
	{
		Box after;
		gboolean ok = measure(display, wins[PL_IDX], &after);

		g_assert_true(ok);
		g_assert_cmpint(after.x, ==, dragged.x);
		g_assert_cmpint(after.y, ==, dragged.y);
	}
	trigger_bring_into_view(display, wins[MAIN_IDX]);
	wait_settled_boxes(display, wins, boxes);
	recovery_x = screen_w - 32;
	g_assert_cmpint(boxes[PL_IDX].x, ==, recovery_x);
	g_assert_cmpint(boxes[PL_IDX].y, ==, dragged.y);
	quit_cleanly(child);
	assert_config_equals(home, "playlist_x", dragged.x);
	assert_config_equals(home, "playlist_y", dragged.y);
	assert_config_equals(home, "playlist_recovery_x", recovery_x);
	g_assert_cmpint(dragged.x, !=, before_x);

	launch_windows(display, home, wins, boxes, &child);
	g_assert_cmpint(boxes[PL_IDX].x, ==, recovery_x);
	g_assert_cmpint(boxes[PL_IDX].y, ==, dragged.y);
	g_assert_cmpint(boxes[PL_IDX].width, ==, 400);
	quit_cleanly(child);
	assert_config_equals(home, "playlist_x", dragged.x);
	assert_config_equals(home, "playlist_recovery_x", recovery_x);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(home);
	g_free(home);
}

static void test_move_recovered_window_records_new_intended(void)
{
	gchar *home = g_dir_make_tmp("xmms-recovery-move-XXXXXX", NULL);
	Display *display;
	Window wins[4];
	Box boxes[4], moved;
	GPid child;
	gint value = 0;
	const gchar *content =
		"[xmms]\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"save_window_positions=TRUE\n"
		"snap_windows=FALSE\n"
		"player_x=20\nplayer_y=20\nplayer_visible=TRUE\n"
		"equalizer_x=20\nequalizer_y=136\nequalizer_visible=TRUE\n"
		"playlist_x=1400\nplaylist_y=400\n"
		"playlist_width=400\nplaylist_height=260\n"
		"playlist_visible=TRUE\n"
		"skin_scale=1.0\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nwindow_scale=1\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n"
		"window_x=900\nwindow_y=500\n"
		"window_width=240\nwindow_height=250\n";

	test_set_phase("move-records/display");
	display = XOpenDisplay(g_getenv("DISPLAY"));

	g_assert_nonnull(home);
	g_assert_nonnull(display);
	test_set_phase("move-records/config");
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	write_config(home, content);
	launch_windows(display, home, wins, boxes, &child);
	g_assert_cmpint(boxes[PL_IDX].x, ==, 1248);
	trigger_bring_into_view(display, wins[MAIN_IDX]);
	wait_settled_boxes(display, wins, boxes);
	drag_from_to(display, wins[PL_IDX], boxes[PL_IDX], 20, 6,
		     boxes[PL_IDX].x + 20 - 300,
		     boxes[PL_IDX].y + 6 - 100, &moved);
	g_assert_cmpint(moved.x, ==, boxes[PL_IDX].x - 300);
	g_assert_cmpint(moved.y, ==, boxes[PL_IDX].y - 100);
	quit_cleanly(child);
	assert_config_equals(home, "playlist_x", moved.x);
	assert_config_equals(home, "playlist_y", moved.y);
	g_assert_false(read_int(home, "xmms", "playlist_recovery_x", &value));
	launch_windows(display, home, wins, boxes, &child);
	g_assert_cmpint(boxes[PL_IDX].x, ==, moved.x);
	g_assert_cmpint(boxes[PL_IDX].y, ==, moved.y);
	quit_cleanly(child);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(home);
	g_free(home);
}

static void test_resize_recovered_playlist_preserves_intended(void)
{
	gchar *home = g_dir_make_tmp("xmms-recovery-resize-XXXXXX", NULL);
	Display *display;
	Window wins[4];
	Box boxes[4], resized;
	GPid child;
	gint value = 0;
	const gchar *content =
		"[xmms]\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"save_window_positions=TRUE\n"
		"snap_windows=FALSE\n"
		"player_x=20\nplayer_y=20\nplayer_visible=TRUE\n"
		"equalizer_x=20\nequalizer_y=136\nequalizer_visible=TRUE\n"
		"playlist_x=600\nplaylist_y=-200\n"
		"playlist_width=400\nplaylist_height=260\n"
		"playlist_visible=TRUE\n"
		"skin_scale=1.0\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nwindow_scale=1\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n"
		"window_x=900\nwindow_y=500\n"
		"window_width=240\nwindow_height=250\n";

	test_set_phase("resize-preserves/display");
	display = XOpenDisplay(g_getenv("DISPLAY"));

	g_assert_nonnull(home);
	g_assert_nonnull(display);
	test_set_phase("resize-preserves/config");
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	write_config(home, content);
	launch_windows(display, home, wins, boxes, &child);
	g_assert_cmpint(boxes[PL_IDX].y, ==, -7);
	fake_motion(display, boxes[PL_IDX].x + 20, boxes[PL_IDX].y + 6);
	fake_button(display, TRUE);
	g_usleep(100000);
	fake_button(display, FALSE);
	wait_settled_box(display, wins[PL_IDX], &boxes[PL_IDX]);
	g_assert_cmpint(boxes[PL_IDX].y, ==, -7);
	{
		gint grip_x = boxes[PL_IDX].x + boxes[PL_IDX].width - 10;
		gint grip_y = boxes[PL_IDX].y + boxes[PL_IDX].height - 10;

		drag_from_to(display, wins[PL_IDX], boxes[PL_IDX],
			     boxes[PL_IDX].width - 10,
			     boxes[PL_IDX].height - 10,
			     grip_x + 50, grip_y + 30, &resized);
	}
	g_assert_cmpint(resized.width, >, 400);
	g_assert_cmpint(resized.height, >, 260);
	quit_cleanly(child);
	assert_config_equals(home, "playlist_x", 600);
	assert_config_equals(home, "playlist_y", -200);
	g_assert_true(read_int(home, "xmms", "playlist_width", &value));
	g_assert_cmpint(value, ==, resized.width);
	g_assert_true(read_int(home, "xmms", "playlist_height", &value));
	g_assert_cmpint(value, ==, resized.height);
	launch_windows(display, home, wins, boxes, &child);
	g_assert_cmpint(boxes[PL_IDX].x, ==, 600);
	g_assert_cmpint(boxes[PL_IDX].y, ==, -7);
	g_assert_cmpint(boxes[PL_IDX].width, ==, resized.width);
	g_assert_cmpint(boxes[PL_IDX].height, ==, resized.height);
	quit_cleanly(child);
	assert_config_equals(home, "playlist_y", -200);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(home);
	g_free(home);
}

int main(int argc, char **argv)
{
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("WAYLAND_DISPLAY");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/window-recovery-behavior/offscreen-drag-command-restart",
			test_offscreen_drag_recovers_only_on_command_and_survives);
	g_test_add_func("/window-recovery-behavior/move-records-intended",
			test_move_recovered_window_records_new_intended);
	g_test_add_func("/window-recovery-behavior/resize-preserves-intended",
			test_resize_recovered_playlist_preserves_intended);
	return g_test_run();
}
