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
#include <X11/extensions/XTest.h>

#include "test-spawn-common.h"
#include "ui-case-set.h"
#include "../libxmms/configfile.h"
#include "../libxmms/xmmsctrl.h"
#include "../xmms/cvr_default.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

typedef struct
{
	gint x;
	gint y;
	gint width;
	gint height;
} WindowBox;

static const gchar *window_titles[4] = {
	"XMMS", "XMMS Equalizer", "CoverViewerXP", "XMMS Playlist"
};

enum
{
	MAIN_IDX = 0,
	EQ_IDX = 1,
	CVR_IDX = 2,
	PL_IDX = 3
};

static Display *open_test_display(void)
{
	Display *display = XOpenDisplay(g_getenv("DISPLAY"));

	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	return display;
}

static gboolean measure_window(Display *display, Window window,
			       WindowBox *box)
{
	XWindowAttributes attrs;
	Window root = DefaultRootWindow(display);
	Window child;
	int x, y;
	if (window == None ||
	    !XGetWindowAttributes(display, window, &attrs) ||
	    attrs.map_state != IsViewable)
		return FALSE;
	if (!XTranslateCoordinates(display, window, root, 0, 0, &x, &y,
				   &child))
		return FALSE;
	box->x = x;
	box->y = y;
	box->width = attrs.width;
	box->height = attrs.height;
	return box->width > 0 && box->height > 0;
}

static gboolean seams_touch(const WindowBox b[4])
{
	gint main_right = b[MAIN_IDX].x + b[MAIN_IDX].width;
	gint main_bottom = b[MAIN_IDX].y + b[MAIN_IDX].height;
	gint eq_bottom = b[EQ_IDX].y + b[EQ_IDX].height;
	gint pl_right = b[PL_IDX].x + b[PL_IDX].width;
	return b[EQ_IDX].x == b[MAIN_IDX].x &&
		b[EQ_IDX].y == main_bottom &&
		b[PL_IDX].x == b[MAIN_IDX].x &&
		b[PL_IDX].y == eq_bottom &&
		b[CVR_IDX].x == main_right &&
		b[CVR_IDX].y == b[MAIN_IDX].y &&
		b[CVR_IDX].x + b[CVR_IDX].width == pl_right &&
		b[CVR_IDX].y + b[CVR_IDX].height == b[PL_IDX].y;
}

static gboolean nominal_layout(const WindowBox b[4], gint scale)
{
	return b[MAIN_IDX].width == 275 * scale &&
		b[MAIN_IDX].height == 116 * scale &&
		b[EQ_IDX].width == 275 * scale &&
		b[EQ_IDX].height == 116 * scale &&
		b[CVR_IDX].width == 275 * scale &&
		b[CVR_IDX].height == 232 * scale &&
		b[PL_IDX].width == 550 * scale &&
		b[PL_IDX].height == 232 * scale;
}

static gboolean same_boxes(const WindowBox a[4], const WindowBox b[4])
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

static gboolean poll_windows(Display *display, const Window wins[4],
			     WindowBox out[4], gint scale,
			     gboolean check_center, gboolean check_nominal)
{
	WindowBox previous[4], last_measured[4];
	gint screen_w = DisplayWidth(display, DefaultScreen(display));
	gint screen_h = DisplayHeight(display, DefaultScreen(display));
	gint stable = 0;
	gint attempt;
	memset(previous, 0, sizeof(previous));
	memset(last_measured, 0, sizeof(last_measured));
	for (attempt = 0; attempt < 600; attempt++)
	{
		WindowBox current[4];
		gboolean ok = TRUE;
		guint i;
		for (i = 0; i < 4; i++)
		{
			if (!measure_window(display, wins[i], &current[i]))
				ok = FALSE;
		}
		if (ok)
			memcpy(last_measured, current, sizeof(current));
		if (ok && check_nominal &&
		    (!nominal_layout(current, scale) ||
		     !seams_touch(current)))
			ok = FALSE;
		if (ok && check_center)
		{
			gint expected_x = (screen_w - 550 * scale) / 2;
			gint expected_y = (screen_h - 464 * scale) / 2;
			if (expected_x < 0)
				expected_x = 0;
			if (expected_y < 0)
				expected_y = 0;
			if (current[MAIN_IDX].x != expected_x ||
			    current[MAIN_IDX].y != expected_y)
				ok = FALSE;
		}
		if (ok)
		{
			if (stable > 0 && same_boxes(current, previous))
				stable++;
			else
				stable = 1;
			memcpy(previous, current, sizeof(current));
			if (stable >= 10)
			{
				memcpy(out, current, sizeof(current));
				return TRUE;
			}
		}
		else
			stable = 0;
		g_usleep(20000);
	}
	for (attempt = 0; attempt < 4; attempt++)
		g_test_message("window %u last box (%d,%d %dx%d)", attempt,
			       last_measured[attempt].x,
			       last_measured[attempt].y,
			       last_measured[attempt].width,
			       last_measured[attempt].height);
	return FALSE;
}

static void find_four_windows(Display *display, Window wins[4])
{
	guint i;
	for (i = 0; i < 4; i++)
	{
		wins[i] = test_wait_for_window_attempts(display, window_titles[i],
							250);
		g_assert_cmpuint(wins[i], !=, None);
	}
}

static GPid spawn_player(const gchar *home, const gchar *display_name)
{
	const gchar *arguments[] = { (const gchar *) XMMS_BINARY, NULL };
	gchar **environment;
	GPid child = 0;
	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", home, TRUE);
	if (display_name)
		environment = g_environ_setenv(environment, "DISPLAY",
					       display_name, TRUE);
	environment = g_environ_setenv(environment, "TMPDIR",
				       g_get_tmp_dir(), TRUE);
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11", TRUE);
	environment = g_environ_setenv(environment, "GSK_RENDERER", "cairo", TRUE);
	environment = g_environ_unsetenv(environment, "WAYLAND_DISPLAY");
	environment = g_environ_unsetenv(environment, "XMMS_SOCKET_ABSTRACT");
	environment = g_environ_unsetenv(environment, "XMMS_USER_DIR");
	environment = g_environ_unsetenv(environment, "GDK_SCALE");
	test_spawn_with_env(arguments, environment, NULL, NULL, &child);
	g_strfreev(environment);
	return child;
}

static void quit_cleanly(GPid child)
{
	gint status = 0;
	gboolean exited = FALSE;
	guint i;

	gboolean running = xmms_remote_is_running(0);

	g_assert_true(running);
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
		gboolean normal = WIFEXITED(status);
		gint code = normal ? WEXITSTATUS(status) : -1;

		g_assert_true(normal);
		g_assert_cmpint(code, ==, 0);
	}
	g_assert_true(exited);
}

static gboolean saved_int(ConfigFile *file, const gchar *section,
			  const gchar *key, gint expected)
{
	gint value = 0;
	return xmms_cfg_read_int(file, section, key, &value) &&
		value == expected;
}

static gboolean saved_config_matches(const gchar *path,
				     const WindowBox boxes[4])
{
	ConfigFile *file = xmms_cfg_open_file((gchar *) path);
	gboolean flag = FALSE, ok = FALSE;
	gchar *plugins = NULL;
	if (!file)
		return FALSE;
	ok = xmms_cfg_read_boolean(file, CVR_DEFAULT_SECTION,
				   CVR_DEFAULT_MARKER_KEY, &flag) && flag &&
		saved_int(file, CVR_DEFAULT_SECTION, "window_width", 275) &&
		saved_int(file, CVR_DEFAULT_SECTION, "window_height", 232) &&
		saved_int(file, CVR_DEFAULT_SECTION, "window_x",
			  boxes[CVR_IDX].x) &&
		saved_int(file, CVR_DEFAULT_SECTION, "window_y",
			  boxes[CVR_IDX].y) &&
		saved_int(file, "xmms", "player_x", boxes[MAIN_IDX].x) &&
		saved_int(file, "xmms", "player_y", boxes[MAIN_IDX].y) &&
		saved_int(file, "xmms", "equalizer_x", boxes[EQ_IDX].x) &&
		saved_int(file, "xmms", "equalizer_y", boxes[EQ_IDX].y) &&
		saved_int(file, "xmms", "playlist_x", boxes[PL_IDX].x) &&
		saved_int(file, "xmms", "playlist_y", boxes[PL_IDX].y) &&
		saved_int(file, "xmms", "playlist_width", 550) &&
		saved_int(file, "xmms", "playlist_height", 232) &&
		xmms_cfg_read_boolean(file, "xmms", "equalizer_visible",
				      &flag) && flag &&
		xmms_cfg_read_boolean(file, "xmms", "playlist_visible",
				      &flag) && flag &&
		xmms_cfg_read_string(file, "xmms", "enabled_gplugins",
				     &plugins);
	if (ok)
		ok = cvr_default_plugin_listed(plugins);
	g_free(plugins);
	xmms_cfg_free(file);
	return ok;
}

static void dump_saved_config(const gchar *path)
{
	gchar *contents = NULL;
	gboolean read = g_file_get_contents(path, &contents, NULL, NULL);
	g_test_message("config path: %s readable=%d\n%s", path, read,
		       read ? contents : "");
	g_free(contents);
}

static void assert_saved_config(const gchar *home, const WindowBox boxes[4])
{
	gchar *path = g_build_filename(home, ".xmms", "config", NULL);
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	gboolean ok = FALSE;
	while (!(ok = saved_config_matches(path, boxes)) &&
	       g_get_monotonic_time() < deadline)
		g_usleep(20000);
	if (!ok)
		dump_saved_config(path);
	g_assert_true(ok);
	g_free(path);
}

static void set_dpi_rdb(Display *display, gint dpi, gchar **saved_rdb)
{
	gchar *value = g_strdup_printf("Xft.dpi: %d\n", dpi);

	if (saved_rdb)
		*saved_rdb = test_read_resource_manager(display);
	test_write_resource_manager(display, value);
	g_free(value);
}

static void restore_rdb(Display *display, gchar *saved_rdb)
{
	test_write_resource_manager(display, saved_rdb);
	g_free(saved_rdb);
}

static void test_fresh_scale2_and_relaunch(void)
{
	gchar *home = g_dir_make_tmp("xmms-cvr-layout-s2-XXXXXX", NULL);
	Display *display = open_test_display();
	gchar *saved_rdb = NULL;
	GPid child;
	Window wins[4];
	WindowBox boxes[4], before_tick[4], relaunch_boxes[4];
	guint i;

	set_dpi_rdb(display, 96, &saved_rdb);
	child = spawn_player(home, NULL);
	find_four_windows(display, wins);
	g_assert_true(poll_windows(display, wins, boxes, 2, TRUE, TRUE));
	assert_saved_config(home, boxes);

	g_usleep(600000);
	for (i = 0; i < 4; i++)
	{
		gboolean measured = measure_window(display, wins[i],
						   &before_tick[i]);

		g_assert_true(measured);
	}
	g_assert_true(same_boxes(boxes, before_tick));

	quit_cleanly(child);
	assert_saved_config(home, boxes);

	child = spawn_player(home, NULL);
	find_four_windows(display, wins);
	g_assert_true(poll_windows(display, wins, relaunch_boxes, 2, FALSE, TRUE));
	g_assert_true(same_boxes(boxes, relaunch_boxes));
	g_usleep(600000);
	g_assert_true(poll_windows(display, wins, relaunch_boxes, 2, FALSE, TRUE));
	g_assert_true(same_boxes(boxes, relaunch_boxes));
	quit_cleanly(child);

	restore_rdb(display, saved_rdb);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(home);
	g_free(home);
}

static void test_fresh_scale3_scaled_layout(void)
{
	gchar *home = g_dir_make_tmp("xmms-cvr-layout-s3-XXXXXX", NULL);
	gchar *xvfb_display = NULL;
	gchar *saved_rdb = NULL;
	GPid xvfb_pid = 0;
	GPid child;
	Display *display;
	Window wins[4];
	WindowBox boxes[4];

	gboolean started = test_start_xvfb("2560x1440x24", &xvfb_pid,
					   &xvfb_display);

	g_assert_true(started);
	display = XOpenDisplay(xvfb_display);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();

	set_dpi_rdb(display, 144, &saved_rdb);
	child = spawn_player(home, xvfb_display);
	find_four_windows(display, wins);
	g_assert_true(poll_windows(display, wins, boxes, 3, TRUE, TRUE));
	assert_saved_config(home, boxes);
	quit_cleanly(child);
	assert_saved_config(home, boxes);

	restore_rdb(display, saved_rdb);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_terminate_child(xvfb_pid);
	g_free(xvfb_display);
	test_remove_tree(home);
	g_free(home);
}

static void test_group_move_follows_edge_docked(void)
{
	gchar *home = g_dir_make_tmp("xmms-cvr-layout-move-XXXXXX", NULL);
	Display *display = open_test_display();
	gchar *saved_rdb = NULL;
	GPid child;
	Window wins[4];
	WindowBox before[4], after[4];
	gint s = 2;
	gint start_x, start_y, end_x, end_y, dx, dy, main_dx, main_dy;
	gint i;

	set_dpi_rdb(display, 96, &saved_rdb);
	child = spawn_player(home, NULL);
	find_four_windows(display, wins);
	g_assert_true(poll_windows(display, wins, before, s, TRUE, TRUE));

	start_x = before[MAIN_IDX].x + 100 * s;
	start_y = before[MAIN_IDX].y + 7 * s;
	dx = 40;
	dy = -12;
	end_x = start_x + dx;
	end_y = start_y + dy;

	test_fake_pointer(display, start_x, start_y);
	test_fake_button(display, Button1, TRUE);
	g_usleep(150000);
	for (i = 1; i <= 8; i++)
	{
		test_fake_pointer(display, start_x + dx * i / 8,
				  start_y + dy * i / 8);
		g_usleep(25000);
	}
	XSync(display, FALSE);
	test_fake_button(display, Button1, FALSE);
	g_usleep(300000);

	g_assert_true(poll_windows(display, wins, after, s, FALSE, TRUE));
	main_dx = after[MAIN_IDX].x - before[MAIN_IDX].x;
	main_dy = after[MAIN_IDX].y - before[MAIN_IDX].y;
	g_assert_cmpint(main_dx, >=, 20);
	g_assert_cmpint(main_dy, !=, 0);
	for (i = EQ_IDX; i < 4; i++)
	{
		g_assert_cmpint(after[i].x - before[i].x, ==, main_dx);
		g_assert_cmpint(after[i].y - before[i].y, ==, main_dy);
	}
	g_assert_true(seams_touch(after));

	quit_cleanly(child);
	restore_rdb(display, saved_rdb);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(home);
	g_free(home);
}

void cvr_layout_add_scale1_case(void);

int main(int argc, char **argv)
{
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("WAYLAND_DISPLAY");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_test_init(&argc, &argv, NULL);
	g_test_message("ui-case-set=%s", ui_case_set_name());
	if (!ui_case_set_representative())
	{
		g_test_add_func("/cvr-default-layout-e2e/fresh-scale2-and-relaunch", test_fresh_scale2_and_relaunch);
		g_test_add_func("/cvr-default-layout-e2e/fresh-scale3-scaled-layout", test_fresh_scale3_scaled_layout);
	}
	g_test_add_func("/cvr-default-layout-e2e/group-move-follows-edge-docked",
			test_group_move_follows_edge_docked);
	cvr_layout_add_scale1_case();
	return g_test_run();
}
