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

static void trigger_bring_into_view(Display *display, Window main_window)
{
	KeyCode control = XKeysymToKeycode(display, XK_Control_L);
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

static void test_bring_into_view_recovers_inaccessible(void)
{
	gchar *home = g_dir_make_tmp("xmms-window-recovery-XXXXXX", NULL);
	const gchar *content =
		"[xmms]\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"save_window_positions=TRUE\n"
		"snap_windows=FALSE\n"
		"player_x=50\nplayer_y=60\nplayer_visible=TRUE\n"
		"equalizer_x=500\nequalizer_y=60\nequalizer_visible=TRUE\n"
		"playlist_x=1400\nplaylist_y=400\n"
		"playlist_width=400\nplaylist_height=260\n"
		"playlist_visible=TRUE\n"
		"skin_scale=1.0\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nwindow_scale=1\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n"
		"window_x=-500\nwindow_y=300\n"
		"window_width=300\nwindow_height=250\n";
	Display *display = XOpenDisplay(g_getenv("DISPLAY"));
	Window wins[4];
	Box before[4], after[4];
	GPid child;
	gint i;

	g_assert_nonnull(home);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	write_config(home, content);
	child = spawn_player(home);
	for (i = 0; i < 4; i++)
	{
		wins[i] = test_wait_for_window_attempts(display, titles[i],
							250);
		g_assert_cmpuint(wins[i], !=, None);
	}
	wait_settled_boxes(display, wins, before);
	g_assert_cmpint(before[MAIN_IDX].x, ==, 50);
	g_assert_cmpint(before[EQ_IDX].x, ==, 500);
	g_assert_cmpint(before[PL_IDX].x, ==, 1248);
	g_assert_cmpint(before[PL_IDX].width, ==, 400);
	g_assert_cmpint(before[PL_IDX].height, ==, 260);
	g_assert_cmpint(before[CVR_IDX].x, ==, -229);
	g_assert_cmpint(before[CVR_IDX].width, ==, 300);
	g_assert_cmpint(before[CVR_IDX].height, ==, 250);

	trigger_bring_into_view(display, wins[MAIN_IDX]);
	wait_settled_boxes(display, wins, after);

	g_assert_cmpint(after[MAIN_IDX].x, ==, before[MAIN_IDX].x);
	g_assert_cmpint(after[MAIN_IDX].y, ==, before[MAIN_IDX].y);
	g_assert_cmpint(after[EQ_IDX].x, ==, before[EQ_IDX].x);
	g_assert_cmpint(after[EQ_IDX].y, ==, before[EQ_IDX].y);
	g_assert_cmpint(after[PL_IDX].width, ==, 400);
	g_assert_cmpint(after[PL_IDX].height, ==, 260);
	g_assert_cmpint(after[PL_IDX].x, ==, 1248);
	g_assert_cmpint(after[PL_IDX].y, ==, 400);
	g_assert_cmpint(after[CVR_IDX].width, ==, 300);
	g_assert_cmpint(after[CVR_IDX].height, ==, 250);
	g_assert_cmpint(after[CVR_IDX].x, ==, -229);
	g_assert_cmpint(after[CVR_IDX].y, ==, 300);

	quit_cleanly(child);
	{
		gchar *path = g_build_filename(home, ".xmms", "config", NULL);
		ConfigFile *file = xmms_cfg_open_file(path);
		gint value = 0;

		g_assert_nonnull(file);
		g_assert_true(xmms_cfg_read_int(file, "xmms", "playlist_x", &value));
		g_assert_cmpint(value, ==, 1400);
		g_assert_true(xmms_cfg_read_int(file, "xmms",
						"playlist_recovery_x", &value));
		g_assert_cmpint(value, ==, 1248);
		g_assert_true(xmms_cfg_read_int(file, "coverviewerxp",
						"window_x", &value));
		g_assert_cmpint(value, ==, -500);
		g_assert_true(xmms_cfg_read_int(file, "coverviewerxp",
						"window_recovery_x", &value));
		g_assert_cmpint(value, ==, -229);
		xmms_cfg_free(file);
		g_free(path);
	}
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(home);
	g_free(home);
}

static void test_bring_into_view_moves_docked_group(void)
{
	gchar *home = g_dir_make_tmp("xmms-window-recovery-group-XXXXXX", NULL);
	const gchar *content =
		"[xmms]\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"save_window_positions=TRUE\n"
		"snap_windows=FALSE\n"
		"player_x=50\nplayer_y=-80\nplayer_visible=TRUE\n"
		"equalizer_x=50\nequalizer_y=36\nequalizer_visible=TRUE\n"
		"playlist_x=50\nplaylist_y=300\n"
		"playlist_width=550\nplaylist_height=232\n"
		"playlist_visible=TRUE\n"
		"skin_scale=1.0\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nwindow_scale=1\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n"
		"window_x=650\nwindow_y=60\n"
		"window_width=300\nwindow_height=250\n";
	Display *display = XOpenDisplay(g_getenv("DISPLAY"));
	Window wins[4];
	Box before[4], after[4];
	gint i;

	g_assert_nonnull(home);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	write_config(home, content);
	{
		GPid child = spawn_player(home);

		for (i = 0; i < 4; i++)
		{
			wins[i] = test_wait_for_window_attempts(
				display, titles[i], 250);
			g_assert_cmpuint(wins[i], !=, None);
		}
		wait_settled_boxes(display, wins, before);
		g_assert_cmpint(before[MAIN_IDX].y, ==, -7);
		g_assert_cmpint(before[EQ_IDX].y, ==, 109);
		trigger_bring_into_view(display, wins[MAIN_IDX]);
		wait_settled_boxes(display, wins, after);
		g_assert_cmpint(after[MAIN_IDX].x, ==, 50);
		g_assert_cmpint(after[MAIN_IDX].y, ==, -7);
		g_assert_cmpint(after[EQ_IDX].x, ==, 50);
		g_assert_cmpint(after[EQ_IDX].y, ==, 109);
		g_assert_cmpint(after[PL_IDX].x, ==, 50);
		g_assert_cmpint(after[PL_IDX].y, ==, 300);
		g_assert_cmpint(after[CVR_IDX].x, ==, 650);
		g_assert_cmpint(after[CVR_IDX].y, ==, 60);
		quit_cleanly(child);
	}
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(home);
	g_free(home);
}

static void test_startup_restores_intended_and_keeps_saved_recovery(void)
{
	gchar *home = g_dir_make_tmp("xmms-window-recovery-restore-XXXXXX", NULL);
	const gchar *content =
		"[xmms]\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"save_window_positions=TRUE\n"
		"snap_windows=FALSE\n"
		"player_x=50\nplayer_y=60\nplayer_visible=TRUE\n"
		"player_recovery_x=900\nplayer_recovery_y=900\n"
		"equalizer_x=500\nequalizer_y=60\nequalizer_visible=TRUE\n"
		"playlist_x=1400\nplaylist_y=400\n"
		"playlist_recovery_x=100\nplaylist_recovery_y=120\n"
		"playlist_width=400\nplaylist_height=260\n"
		"playlist_visible=TRUE\n"
		"skin_scale=1.0\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nwindow_scale=1\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n"
		"window_x=650\nwindow_y=300\n"
		"window_width=300\nwindow_height=250\n";
	Display *display = XOpenDisplay(g_getenv("DISPLAY"));
	Window wins[4];
	Box boxes[4];
	GPid child;
	gint i;

	g_assert_nonnull(home);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	write_config(home, content);
	child = spawn_player(home);
	for (i = 0; i < 4; i++)
	{
		wins[i] = test_wait_for_window_attempts(display, titles[i],
							250);
		g_assert_cmpuint(wins[i], !=, None);
	}
	wait_settled_boxes(display, wins, boxes);
	g_assert_cmpint(boxes[MAIN_IDX].x, ==, 50);
	g_assert_cmpint(boxes[MAIN_IDX].y, ==, 60);
	g_assert_cmpint(boxes[PL_IDX].x, ==, 100);
	g_assert_cmpint(boxes[PL_IDX].y, ==, 120);
	g_assert_cmpint(boxes[PL_IDX].width, ==, 400);
	g_assert_cmpint(boxes[PL_IDX].height, ==, 260);
	quit_cleanly(child);
	{
		gchar *path = g_build_filename(home, ".xmms", "config", NULL);
		ConfigFile *file = xmms_cfg_open_file(path);
		gint value = 0;

		g_assert_nonnull(file);
		g_assert_false(xmms_cfg_read_int(file, "xmms",
						 "player_recovery_x", &value));
		g_assert_true(xmms_cfg_read_int(file, "xmms", "player_x", &value));
		g_assert_cmpint(value, ==, 50);
		g_assert_true(xmms_cfg_read_int(file, "xmms",
						"playlist_recovery_x", &value));
		g_assert_cmpint(value, ==, 100);
		g_assert_true(xmms_cfg_read_int(file, "xmms", "playlist_x", &value));
		g_assert_cmpint(value, ==, 1400);
		xmms_cfg_free(file);
		g_free(path);
	}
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
	g_test_add_func("/window-recovery-e2e/recovers-inaccessible",
			test_bring_into_view_recovers_inaccessible);
	g_test_add_func("/window-recovery-e2e/moves-docked-group",
			test_bring_into_view_moves_docked_group);
	g_test_add_func("/window-recovery-e2e/startup-restores-intended",
			test_startup_restores_intended_and_keeps_saved_recovery);
	return g_test_run();
}
