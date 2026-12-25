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

#include "test-cvr-upgrade-e2e.h"
#include <glib/gstdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include <string.h>

Display *open_test_display(void)
{
	Display *display = NULL;
	guint attempt;

	for (attempt = 0; attempt < 50 && !display; attempt++)
	{
		display = XOpenDisplay(g_getenv("DISPLAY"));
		if (!display)
			g_usleep(20000);
	}
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	return display;
}

gboolean rects_equal(const WinRect *a, const WinRect *b)
{
	if (a->visible != b->visible)
		return FALSE;
	if (!a->visible)
		return TRUE;
	return a->x == b->x && a->y == b->y && a->w == b->w && a->h == b->h;
}
gboolean sets_equal(const WinSet *a, const WinSet *b)
{
	return rects_equal(&a->main_r, &b->main_r) &&
	       rects_equal(&a->eq_r, &b->eq_r) &&
	       rects_equal(&a->pl_r, &b->pl_r) &&
	       rects_equal(&a->cvr_r, &b->cvr_r) &&
	       a->cvr_present == b->cvr_present;
}

WinRect measure_window(Display *d, Window w)
{
	WinRect r = { 0, 0, 0, 0, FALSE };
	XWindowAttributes attrs;
	Window child;
	int rx = 0, ry = 0;

	if (w == None)
		return r;
	if (XGetWindowAttributes(d, w, &attrs))
	{
		r.w = attrs.width;
		r.h = attrs.height;
		r.visible = attrs.map_state == IsViewable;
	}
	if (XTranslateCoordinates(d, w, DefaultRootWindow(d), 0, 0,
				  &rx, &ry, &child))
	{
		r.x = rx;
		r.y = ry;
	}
	return r;
}

void sample_windows(Display *d, WinSet *out)
{
	Window m, eq, pl, cvr;

	memset(out, 0, sizeof (*out));
	m = test_find_mapped_window(d, DefaultRootWindow(d), "XMMS");
	eq = test_find_mapped_window(d, DefaultRootWindow(d), "XMMS Equalizer");
	pl = test_find_mapped_window(d, DefaultRootWindow(d), "XMMS Playlist");
	cvr = test_find_mapped_window(d, DefaultRootWindow(d), "CoverViewerXP");
	out->main_r = measure_window(d, m);
	out->eq_r = measure_window(d, eq);
	out->pl_r = measure_window(d, pl);
	out->cvr_r = measure_window(d, cvr);
	out->cvr_present = cvr != None;
}

gboolean wait_stable_set_vis(Display *d, gboolean want_main, gboolean want_eq,
			     gboolean want_pl, gboolean want_cvr, WinSet *out)
{
	WinSet prev, cur;
	guint attempt, stable = 0;

	memset(&prev, 0, sizeof (prev));
	for (attempt = 0; attempt < 500; attempt++)
	{
		sample_windows(d, &cur);
		if ((cur.main_r.visible == want_main) &&
		    (cur.eq_r.visible == want_eq) &&
		    (cur.pl_r.visible == want_pl) &&
		    (cur.cvr_present == want_cvr))
		{
			if (sets_equal(&cur, &prev))
				stable++;
			else
				stable = 0;
			if (stable >= 10)
			{
				*out = cur;
				return TRUE;
			}
		}
		else
		{
			stable = 0;
		}
		prev = cur;
		g_usleep(20000);
	}
	return FALSE;
}

gboolean wait_stable_set(Display *d, gboolean want_eq, gboolean want_pl,
				gboolean want_cvr, WinSet *out)
{
	return wait_stable_set_vis(d, TRUE, want_eq, want_pl, want_cvr, out);
}

gboolean wait_cvr_size(Display *d, gint w, gint h)
{
	WinSet cur;
	guint attempt;

	for (attempt = 0; attempt < 500; attempt++)
	{
		sample_windows(d, &cur);
		if (cur.cvr_present && cur.cvr_r.visible && cur.cvr_r.w == w &&
		    cur.cvr_r.h == h)
			return TRUE;
		g_usleep(20000);
	}
	return FALSE;
}

void write_user_config(const gchar *user_dir, const gchar *contents)
{
	gchar *path = g_build_filename(user_dir, "config", NULL);

	g_assert_cmpint(g_mkdir_with_parents(user_dir, 0700), ==, 0);
	{
		gboolean written = g_file_set_contents(path, contents, -1, NULL);

		g_assert_true(written);
	}
	g_free(path);
}

ConfigFile *open_config(const gchar *user_dir)
{
	gchar *path = g_build_filename(user_dir, "config", NULL);
	ConfigFile *file = xmms_cfg_open_file(path);

	g_assert_nonnull(file);
	g_free(path);
	return file;
}

void save_config_file(ConfigFile *file, const gchar *user_dir)
{
	gchar *path = g_build_filename(user_dir, "config", NULL);

	g_assert_true(xmms_cfg_write_file(file, path));
	g_free(path);
}
GPid spawn_player(const gchar *root, const gchar *user_dir)
{
	const gchar *arguments[] = { (const gchar *) XMMS_BINARY, NULL };
	gchar *home = g_build_filename(root, "home", NULL);
	gchar **environment;
	GPid child = 0;

	g_assert_cmpint(g_mkdir_with_parents(home, 0700), ==, 0);
	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", home, TRUE);
	environment = g_environ_setenv(environment, "XMMS_USER_DIR", user_dir, TRUE);
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11", TRUE);
	environment = g_environ_setenv(environment, "GSK_RENDERER", "cairo", TRUE);
	environment = g_environ_unsetenv(environment, "WAYLAND_DISPLAY");
	environment = g_environ_unsetenv(environment, "XMMS_SOCKET_ABSTRACT");

	test_spawn_with_env(arguments, environment, NULL, NULL, &child);
	g_strfreev(environment);
	g_free(home);
	return child;
}

void quit_cleanly(GPid child)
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
	g_assert_true(exited);
	{
		gboolean normal_exit = WIFEXITED(status);
		gint code = normal_exit ? WEXITSTATUS(status) : -1;

		g_assert_true(normal_exit);
		g_assert_cmpint(code, ==, 0);
	}
}
CvrUpgradeRect to_upgrade_rect(const WinRect *r)
{
	CvrUpgradeRect out = { r->x, r->y, r->w, r->h };
	return out;
}

void check_cvr_saved_geometry(const gchar *user_dir, gint x, gint y,
				     gint w, gint h)
{
	ConfigFile *file = open_config(user_dir);
	gint vx = -999, vy = -999, vw = -1, vh = -1;
	gboolean marker = FALSE;
	gchar *list = NULL;

	g_assert_true(xmms_cfg_read_boolean(file, CVR_DEFAULT_SECTION,
					    CVR_DEFAULT_MARKER_KEY, &marker));
	g_assert_true(marker);
	xmms_cfg_read_string(file, "xmms", "enabled_gplugins", &list);
	g_assert_true(cvr_default_plugin_listed(list));
	g_free(list);
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_x", &vx));
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_y", &vy));
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_width", &vw));
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_height", &vh));
	xmms_cfg_free(file);
	g_assert_cmpint(vx, ==, x);
	g_assert_cmpint(vy, ==, y);
	g_assert_cmpint(vw, ==, w);
	g_assert_cmpint(vh, ==, h);
}
