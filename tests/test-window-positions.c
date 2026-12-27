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
#include <glib/gstdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <X11/Xlib.h>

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

static gboolean same_boxes(const Box a[4], const Box b[4])
{
	gint i;

	for (i = 0; i < 4; i++)
	{
		if (a[i].x != b[i].x || a[i].y != b[i].y ||
		    a[i].width != b[i].width ||
		    a[i].height != b[i].height)
			return FALSE;
	}
	return TRUE;
}

static gboolean wait_layout(Display *display, const Window wins[4],
			    gint scale, Box out[4])
{
	gint screen_w = DisplayWidth(display, DefaultScreen(display));
	gint screen_h = DisplayHeight(display, DefaultScreen(display));
	gint main_x = MAX(0, (screen_w - 550 * scale) / 2);
	gint main_y = MAX(0, (screen_h - 464 * scale) / 2);
	Box prev[4] = { 0 }, last[4] = { 0 };
	gint stable = 0, attempt;

	for (attempt = 0; attempt < 500; attempt++)
	{
		Box cur[4];
		gboolean ok = TRUE;
		gint i;

		for (i = 0; i < 4; i++)
			if (!measure(display, wins[i], &cur[i]))
				ok = FALSE;
			else
				last[i] = cur[i];
		if (ok)
			ok = cur[MAIN_IDX].x == main_x &&
				cur[MAIN_IDX].y == main_y &&
				cur[MAIN_IDX].width == 275 * scale &&
				cur[MAIN_IDX].height == 116 * scale &&
				cur[EQ_IDX].x == main_x &&
				cur[EQ_IDX].y == main_y + 116 * scale &&
				cur[EQ_IDX].width == 275 * scale &&
				cur[EQ_IDX].height == 116 * scale &&
				cur[CVR_IDX].x == main_x + 275 * scale &&
				cur[CVR_IDX].y == main_y &&
				cur[CVR_IDX].width == 275 * scale &&
				cur[CVR_IDX].height == 232 * scale &&
				cur[PL_IDX].x == main_x &&
				cur[PL_IDX].y == main_y + 232 * scale &&
				cur[PL_IDX].width == 550 * scale &&
				cur[PL_IDX].height == 232 * scale;
		if (ok && stable > 0 && same_boxes(cur, prev))
			stable++;
		else if (ok)
			stable = 1;
		else
			stable = 0;
		memcpy(prev, cur, sizeof (cur));
		if (stable >= 8)
		{
			memcpy(out, cur, sizeof (cur));
			return TRUE;
		}
		g_usleep(20000);
	}
	for (gint i = 0; i < 4; i++)
		g_test_message("scale %d box %d last %d,%d %dx%d", scale, i,
			       last[i].x, last[i].y, last[i].width,
			       last[i].height);
	return FALSE;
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

static void write_config(const gchar *home, gint scale)
{
	gchar *dir = g_build_filename(home, ".xmms", NULL);
	gchar *path = g_build_filename(dir, "config", NULL);
	gchar *content = g_strdup_printf(
		"[xmms]\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"save_window_positions=FALSE\n"
		"player_x=50\nplayer_y=60\n"
		"equalizer_x=350\nequalizer_y=60\n"
		"playlist_x=50\nplaylist_y=200\n"
		"playlist_width=400\nplaylist_height=260\n"
		"playlist_visible=TRUE\nequalizer_visible=TRUE\n"
		"skin_scale=%d.0\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nwindow_scale=%d\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n"
		"window_x=700\nwindow_y=300\n"
		"window_width=320\nwindow_height=280\n",
		scale, scale);

	g_assert_cmpint(g_mkdir_with_parents(dir, 0700), ==, 0);
	{
		gboolean written = g_file_set_contents(path, content, -1, NULL);

		g_assert_true(written);
	}
	g_free(content);
	g_free(path);
	g_free(dir);
}

static void assert_int_key(ConfigFile *file, const gchar *section,
			   const gchar *key, gint expected)
{
	gint value = G_MININT;

	g_assert_true(xmms_cfg_read_int(file, (gchar *) section,
					(gchar *) key, &value));
	g_assert_cmpint(value, ==, expected);
}

static void assert_saved_positions_preserved(const gchar *home, gint scale)
{
	gchar *path = g_build_filename(home, ".xmms", "config", NULL);
	ConfigFile *file = xmms_cfg_open_file(path);

	g_assert_nonnull(file);
	g_assert_true(strstr(path, "config") != NULL);
	assert_int_key(file, "xmms", "player_x", 50);
	assert_int_key(file, "xmms", "player_y", 60);
	assert_int_key(file, "xmms", "equalizer_x", 350);
	assert_int_key(file, "xmms", "equalizer_y", 60);
	assert_int_key(file, "xmms", "playlist_x", 50);
	assert_int_key(file, "xmms", "playlist_y", 200);
	assert_int_key(file, "xmms", "playlist_width", 400);
	assert_int_key(file, "xmms", "playlist_height", 260);
	assert_int_key(file, "xmms", "window_scale", scale);
	assert_int_key(file, CVR_DEFAULT_SECTION, "window_x", 700);
	assert_int_key(file, CVR_DEFAULT_SECTION, "window_y", 300);
	assert_int_key(file, CVR_DEFAULT_SECTION, "window_width", 320);
	assert_int_key(file, CVR_DEFAULT_SECTION, "window_height", 280);
	xmms_cfg_free(file);
	g_free(path);
}

static void test_disabled_save_uses_default_layout_without_overwriting(void)
{
	Display *display = XOpenDisplay(g_getenv("DISPLAY"));
	gint scale;

	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	for (scale = 1; scale <= 3; scale++)
	{
		gchar *home = g_dir_make_tmp("xmms-window-pos-XXXXXX", NULL);
		Window wins[4];
		Box boxes[4], before[4];
		GPid child;
		gint i;

		g_assert_nonnull(home);
		write_config(home, scale);
		child = spawn_player(home);
		for (i = 0; i < 4; i++)
		{
			wins[i] = test_wait_for_window_attempts(
				display, titles[i], 250);
			g_assert_cmpuint(wins[i], !=, None);
		}
		g_assert_true(wait_layout(display, wins, scale, boxes));
		memcpy(before, boxes, sizeof (boxes));
		g_usleep(400000);
		g_assert_true(wait_layout(display, wins, scale, boxes));
		g_assert_true(same_boxes(before, boxes));
		quit_cleanly(child);
		assert_saved_positions_preserved(home, scale);
		test_remove_tree(home);
		g_free(home);
	}
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
}

int main(int argc, char **argv)
{
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("WAYLAND_DISPLAY");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/window-positions/disabled-save-default-layout",
			test_disabled_save_uses_default_layout_without_overwriting);
	return g_test_run();
}
