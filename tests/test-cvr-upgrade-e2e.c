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
#include <sys/wait.h>
#include <unistd.h>
#include <string.h>

#include "test-spawn-common.h"
#include "../libxmms/configfile.h"
#include "../libxmms/xmmsctrl.h"
#include "../xmms/cvr_default.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

typedef struct
{
	gint x, y, w, h;
	gboolean visible;
} WinRect;

typedef struct
{
	WinRect main_r;
	WinRect eq_r;
	WinRect pl_r;
	WinRect cvr_r;
	gboolean cvr_present;
} WinSet;

typedef struct
{
	gint px, py;
	gint ex, ey;
	gboolean eq_vis;
	gint plx, ply, plw, plh;
	gboolean pl_vis;
} GroupLayout;

static Display *open_test_display(void)
{
	Display *display = XOpenDisplay(g_getenv("DISPLAY"));

	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	return display;
}

static gboolean rects_equal(const WinRect *a, const WinRect *b)
{
	if (a->visible != b->visible)
		return FALSE;
	if (!a->visible)
		return TRUE;
	return a->x == b->x && a->y == b->y && a->w == b->w && a->h == b->h;
}

static gboolean sets_equal(const WinSet *a, const WinSet *b)
{
	return rects_equal(&a->main_r, &b->main_r) &&
	       rects_equal(&a->eq_r, &b->eq_r) &&
	       rects_equal(&a->pl_r, &b->pl_r) &&
	       rects_equal(&a->cvr_r, &b->cvr_r) &&
	       a->cvr_present == b->cvr_present;
}

static WinRect measure_window(Display *d, Window w)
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

static void sample_windows(Display *d, WinSet *out)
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

static gboolean wait_stable_set(Display *d, gboolean want_eq, gboolean want_pl,
				gboolean want_cvr, WinSet *out)
{
	WinSet prev, cur;
	guint attempt, stable = 0;

	memset(&prev, 0, sizeof (prev));
	for (attempt = 0; attempt < 500; attempt++)
	{
		sample_windows(d, &cur);
		if (cur.main_r.visible &&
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

static void write_user_config(const gchar *user_dir, const gchar *contents)
{
	gchar *path = g_build_filename(user_dir, "config", NULL);

	g_assert_cmpint(g_mkdir_with_parents(user_dir, 0700), ==, 0);
	{
		gboolean written = g_file_set_contents(path, contents, -1, NULL);

		g_assert_true(written);
	}
	g_free(path);
}

static ConfigFile *open_config(const gchar *user_dir)
{
	gchar *path = g_build_filename(user_dir, "config", NULL);
	ConfigFile *file = xmms_cfg_open_file(path);

	g_assert_nonnull(file);
	g_free(path);
	return file;
}

static void save_config_file(ConfigFile *file, const gchar *user_dir)
{
	gchar *path = g_build_filename(user_dir, "config", NULL);

	g_assert_true(xmms_cfg_write_file(file, path));
	g_free(path);
}

static gchar *group_xmms_block(const GroupLayout *l)
{
	return g_strdup_printf(
		"[xmms]\n"
		"doublesize=FALSE\n"
		"skin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\n"
		"skin_scale=0\n"
		"window_scale=1\n"
		"player_visible=TRUE\n"
		"player_x=%d\nplayer_y=%d\n"
		"equalizer_x=%d\nequalizer_y=%d\n"
		"equalizer_visible=%s\n"
		"playlist_x=%d\nplaylist_y=%d\n"
		"playlist_width=%d\nplaylist_height=%d\n"
		"playlist_visible=%s\n",
		l->px, l->py, l->ex, l->ey,
		l->eq_vis ? "TRUE" : "FALSE",
		l->plx, l->ply, l->plw, l->plh,
		l->pl_vis ? "TRUE" : "FALSE");
}

static GPid spawn_player(const gchar *root, const gchar *user_dir)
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

static void quit_cleanly(GPid child)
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

static WinSet launch_baseline(const gchar *root, const GroupLayout *layout)
{
	gchar *user_dir = g_build_filename(root, "baseline-profile", NULL);
	gchar *xmms_block = group_xmms_block(layout);
	gchar *cfg_text = g_strconcat(xmms_block,
		"[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n", NULL);
	Display *display = open_test_display();
	WinSet out;
	GPid child;

	write_user_config(user_dir, cfg_text);
	child = spawn_player(root, user_dir);
	{
		gboolean settled = wait_stable_set(display, layout->eq_vis,
						   layout->pl_vis, FALSE, &out);

		g_assert_true(settled);
	}
	quit_cleanly(child);
	XCloseDisplay(display);
	g_free(user_dir);
	g_free(xmms_block);
	g_free(cfg_text);
	return out;
}

static void assert_group_unchanged(const WinSet *got, const WinSet *base)
{
	g_assert_true(rects_equal(&got->main_r, &base->main_r));
	g_assert_true(rects_equal(&got->eq_r, &base->eq_r));
	g_assert_true(rects_equal(&got->pl_r, &base->pl_r));
}

static void assert_no_overlap_with_group(const WinSet *s, gboolean eq_vis,
					 gboolean pl_vis)
{
	WinRect wins[3] = { s->main_r, s->eq_r, s->pl_r };
	gboolean vis[3] = { TRUE, eq_vis, pl_vis };
	guint i;

	for (i = 0; i < 3; i++)
	{
		gboolean overlap;

		if (!vis[i])
			continue;
		overlap = s->cvr_r.x < wins[i].x + wins[i].w &&
			  wins[i].x < s->cvr_r.x + s->cvr_r.w &&
			  s->cvr_r.y < wins[i].y + wins[i].h &&
			  wins[i].y < s->cvr_r.y + s->cvr_r.h;
		g_assert_false(overlap);
	}
}

static CvrUpgradeRect to_upgrade_rect(const WinRect *r)
{
	CvrUpgradeRect out = { r->x, r->y, r->w, r->h };
	return out;
}

static void check_cvr_saved_geometry(const gchar *user_dir, gint x, gint y,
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

static void run_upgrade_placement_case(const GroupLayout *layout,
				       gint expected_candidate)
{
	gchar *root = g_dir_make_tmp("xmms-cvr-up-pos-XXXXXX", NULL);
	gchar *user_dir = g_build_filename(root, "upgrade-profile", NULL);
	gchar *xmms_block = group_xmms_block(layout);
	gchar *cfg_text = g_strconcat(xmms_block,
		"[coverviewerxp]\ncoverviewerxp_default_applied=FALSE\n"
		"window_x=2800\nwindow_y=1900\n"
		"window_width=420\nwindow_height=330\n", NULL);
	Display *display = open_test_display();
	WinSet base, got, second;
	CvrUpgradeGeometryInput in;
	CvrUpgradePlacement want;
	ConfigFile *file;
	gint saved_x, saved_y;
	GPid child;

	base = launch_baseline(root, layout);
	write_user_config(user_dir, cfg_text);
	child = spawn_player(root, user_dir);
	{
		gboolean settled = wait_stable_set(display, layout->eq_vis,
						   layout->pl_vis, TRUE, &got);

		g_assert_true(settled);
	}

	assert_group_unchanged(&got, &base);
	g_assert_cmpint(got.cvr_r.w, ==, CVR_UPGRADE_SKIN_WIDTH);
	g_assert_cmpint(got.cvr_r.h, ==, CVR_UPGRADE_SKIN_HEIGHT);

	file = open_config(user_dir);
	{
		gint vw = 0, vh = 0;

		g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION,
						"window_width", &vw));
		g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION,
						"window_height", &vh));
		g_assert_cmpint(vw, ==, CVR_UPGRADE_SKIN_WIDTH);
		g_assert_cmpint(vh, ==, CVR_UPGRADE_SKIN_HEIGHT);
	}
	xmms_cfg_free(file);

	memset(&in, 0, sizeof (in));
	{
		XWindowAttributes root_attrs;

		g_assert_true(XGetWindowAttributes(display, DefaultRootWindow(display),
						   &root_attrs));
		in.workarea = (CvrUpgradeRect) { 0, 0, root_attrs.width,
						 root_attrs.height };
	}
	in.main_rect = to_upgrade_rect(&got.main_r);
	in.equalizer_rect = to_upgrade_rect(&got.eq_r);
	in.playlist_rect = to_upgrade_rect(&got.pl_r);
	in.main_visible = TRUE;
	in.equalizer_visible = got.eq_r.visible;
	in.playlist_visible = got.pl_r.visible;
	in.cvr_width = got.cvr_r.w;
	in.cvr_height = got.cvr_r.h;
	in.fullscreen = FALSE;
	want = cvr_upgrade_choose_placement(&in);
	g_assert_true(want.place);
	g_assert_cmpint(want.candidate, ==, expected_candidate);
	g_assert_cmpint(got.cvr_r.x, ==, want.rect.x);
	g_assert_cmpint(got.cvr_r.y, ==, want.rect.y);
	if (want.clean)
		assert_no_overlap_with_group(&got, layout->eq_vis, layout->pl_vis);

	quit_cleanly(child);
	check_cvr_saved_geometry(user_dir, got.cvr_r.x, got.cvr_r.y, 275, 232);

	/* Second launch with a shifted main player must reuse saved CVR geometry. */
	file = open_config(user_dir);
	xmms_cfg_write_int(file, "xmms", "player_x", layout->px + 60);
	xmms_cfg_write_int(file, "xmms", "player_y", layout->py + 40);
	save_config_file(file, user_dir);
	xmms_cfg_free(file);

	child = spawn_player(root, user_dir);
	{
		gboolean settled = wait_stable_set(display, layout->eq_vis,
						   layout->pl_vis, TRUE, &second);

		g_assert_true(settled);
	}
	saved_x = second.cvr_r.x;
	saved_y = second.cvr_r.y;
	g_assert_cmpint(saved_x, ==, got.cvr_r.x);
	g_assert_cmpint(saved_y, ==, got.cvr_r.y);
	g_assert_cmpint(second.cvr_r.w, ==, 275);
	g_assert_cmpint(second.cvr_r.h, ==, 232);
	quit_cleanly(child);

	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(root);
	g_free(root);
	g_free(user_dir);
	g_free(xmms_block);
	g_free(cfg_text);
}

static void test_upgrade_eq_beside_main_right_of_eq(void)
{
	GroupLayout layout = { 120, 90, 395, 90, TRUE, 120, 206, 550, 232, TRUE };

	run_upgrade_placement_case(&layout, 1);
}

static void run_candidate_two_case(void)
{
	GroupLayout layout = { 100, 100, 100, 216, FALSE, 100, 120, 700, 260, TRUE };

	run_upgrade_placement_case(&layout, 2);
}

static void test_already_enabled_keeps_saved_geometry(void)
{
	gchar *root = g_dir_make_tmp("xmms-cvr-up-already-XXXXXX", NULL);
	gchar *user_dir = g_build_filename(root, "profile", NULL);
	Display *display = open_test_display();
	WinSet got;
	ConfigFile *file;
	gint vw = 0, vh = 0, vx = 0, vy = 0;
	gboolean marker = FALSE;
	GPid child;

	write_user_config(user_dir,
		"[xmms]\n"
		"doublesize=FALSE\nskin_autoscale=FALSE\nskin_enlarge=FALSE\n"
		"skin_scale=0\nwindow_scale=1\nplayer_x=80\nplayer_y=70\n"
		"playlist_visible=FALSE\nequalizer_visible=FALSE\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"[coverviewerxp]\ncoverviewerxp_default_applied=FALSE\n"
		"window_x=450\nwindow_y=260\nwindow_width=300\nwindow_height=280\n");
	child = spawn_player(root, user_dir);
	{
		gboolean settled = wait_stable_set(display, FALSE, FALSE, TRUE, &got);

		g_assert_true(settled);
	}
	g_assert_cmpint(got.cvr_r.x, ==, 450);
	g_assert_cmpint(got.cvr_r.y, ==, 260);
	g_assert_cmpint(got.cvr_r.w, ==, 300);
	g_assert_cmpint(got.cvr_r.h, ==, 280);
	quit_cleanly(child);

	file = open_config(user_dir);
	g_assert_true(xmms_cfg_read_boolean(file, CVR_DEFAULT_SECTION,
					    CVR_DEFAULT_MARKER_KEY, &marker));
	g_assert_true(marker);
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_x", &vx));
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_y", &vy));
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_width", &vw));
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_height", &vh));
	xmms_cfg_free(file);
	g_assert_cmpint(vx, ==, 450);
	g_assert_cmpint(vy, ==, 260);
	g_assert_cmpint(vw, ==, 300);
	g_assert_cmpint(vh, ==, 280);

	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(root);
	g_free(root);
	g_free(user_dir);
}

static void test_fullscreen_skips_placement_override(void)
{
	gchar *root = g_dir_make_tmp("xmms-cvr-up-fs-XXXXXX", NULL);
	gchar *user_dir = g_build_filename(root, "profile", NULL);
	Display *display = open_test_display();
	WinSet got;
	ConfigFile *file;
	gint vw = 0, vh = 0;
	gboolean marker = FALSE;
	gchar *list = NULL;
	GPid child;

	write_user_config(user_dir,
		"[xmms]\n"
		"doublesize=FALSE\nskin_autoscale=FALSE\nskin_enlarge=FALSE\n"
		"skin_scale=0\nwindow_scale=1\nplayer_x=200\nplayer_y=150\n"
		"playlist_visible=TRUE\nplaylist_x=200\nplaylist_y=266\n"
		"playlist_width=300\nplaylist_height=232\n"
		"equalizer_visible=FALSE\n"
		"[coverviewerxp]\nwindow_x=380\nwindow_y=220\n"
		"window_width=320\nwindow_height=300\nfullscreen=TRUE\n");
	child = spawn_player(root, user_dir);
	{
		gboolean settled = wait_stable_set(display, FALSE, TRUE, TRUE, &got);

		g_assert_true(settled);
	}
	g_usleep(1200000);
	sample_windows(display, &got);

	g_assert_true(got.cvr_r.x != 475 || got.cvr_r.y != 150);

	file = open_config(user_dir);
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_width", &vw));
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_height", &vh));
	xmms_cfg_free(file);
	g_assert_cmpint(vw, ==, 320);
	g_assert_cmpint(vh, ==, 300);

	quit_cleanly(child);
	file = open_config(user_dir);
	g_assert_true(xmms_cfg_read_boolean(file, CVR_DEFAULT_SECTION,
					    CVR_DEFAULT_MARKER_KEY, &marker));
	g_assert_true(marker);
	xmms_cfg_read_string(file, "xmms", "enabled_gplugins", &list);
	g_assert_true(cvr_default_plugin_listed(list));
	g_free(list);
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_width", &vw));
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_height", &vh));
	xmms_cfg_free(file);
	g_assert_cmpint(vw, ==, 320);
	g_assert_cmpint(vh, ==, 300);

	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(root);
	g_free(root);
	g_free(user_dir);
}

static void test_scale_change_rescales_cvr_position_not_skin_size(void)
{
	gchar *root = g_dir_make_tmp("xmms-cvr-up-scale-XXXXXX", NULL);
	gchar *user_dir = g_build_filename(root, "profile", NULL);
	Display *display = open_test_display();
	WinSet got;
	ConfigFile *file;
	gint vw = 0, vh = 0;
	GPid child;

	write_user_config(user_dir,
		"[xmms]\n"
		"window_scale=1\ndoublesize=FALSE\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nskin_scale=2.0\n"
		"player_visible=TRUE\nplayer_x=100\nplayer_y=120\n"
		"playlist_visible=FALSE\nequalizer_visible=FALSE\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n"
		"window_x=300\nwindow_y=240\nwindow_width=300\nwindow_height=290\n");
	child = spawn_player(root, user_dir);
	{
		gboolean settled = wait_stable_set(display, FALSE, FALSE, TRUE, &got);

		g_assert_true(settled);
	}

	g_assert_cmpint(got.cvr_r.x, ==, 600);
	g_assert_cmpint(got.cvr_r.y, ==, 480);
	g_assert_cmpint(got.main_r.x, ==, 200);
	g_assert_cmpint(got.main_r.y, ==, 240);
	g_assert_cmpint(got.cvr_r.x - got.main_r.x, ==, 2 * (300 - 100));
	g_assert_cmpint(got.cvr_r.y - got.main_r.y, ==, 2 * (240 - 120));
	g_assert_cmpint(got.cvr_r.w, ==, 600);
	g_assert_cmpint(got.cvr_r.h, ==, 580);

	quit_cleanly(child);
	file = open_config(user_dir);
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_width", &vw));
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_height", &vh));
	xmms_cfg_free(file);
	g_assert_cmpint(vw, ==, 300);
	g_assert_cmpint(vh, ==, 290);

	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(root);
	g_free(root);
	g_free(user_dir);
}

static void test_upgrade_supersedes_rescaled_stale_coords_with_workarea(void)
{
	gchar *root = g_dir_make_tmp("xmms-cvr-up-supersede-XXXXXX", NULL);
	gchar *user_dir = g_build_filename(root, "profile", NULL);
	Display *display = open_test_display();
	Window root_win = DefaultRootWindow(display);
	unsigned long desktop_val = 0;
	unsigned long workarea_vals[4] = { 0, 60, 1280, 900 };
	CvrUpgradeGeometryInput in;
	CvrUpgradePlacement want;
	WinSet got;
	GPid child;

	XChangeProperty(display, root_win,
			XInternAtom(display, "_NET_CURRENT_DESKTOP", False),
			XA_CARDINAL, 32, PropModeReplace,
			(const unsigned char *) &desktop_val, 1);
	XChangeProperty(display, root_win,
			XInternAtom(display, "_NET_WORKAREA", False),
			XA_CARDINAL, 32, PropModeReplace,
			(const unsigned char *) workarea_vals, 4);
	XSync(display, False);

	write_user_config(user_dir,
		"[xmms]\n"
		"window_scale=1\ndoublesize=FALSE\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nskin_scale=2.0\n"
		"player_visible=TRUE\nplayer_x=60\nplayer_y=120\n"
		"playlist_visible=FALSE\nequalizer_visible=FALSE\n"
		"[coverviewerxp]\n"
		"window_x=900\nwindow_y=700\nwindow_width=360\nwindow_height=360\n");
	child = spawn_player(root, user_dir);
	{
		gboolean settled = wait_stable_set(display, FALSE, FALSE, TRUE, &got);

		g_assert_true(settled);
	}

	g_assert_cmpint(got.cvr_r.w, ==, 275 * 2);
	g_assert_cmpint(got.cvr_r.h, ==, 232 * 2);

	memset(&in, 0, sizeof (in));
	in.workarea = (CvrUpgradeRect) { 0, 60, 1280, 900 };
	in.main_rect = to_upgrade_rect(&got.main_r);
	in.equalizer_rect = to_upgrade_rect(&got.eq_r);
	in.playlist_rect = to_upgrade_rect(&got.pl_r);
	in.main_visible = TRUE;
	in.equalizer_visible = FALSE;
	in.playlist_visible = FALSE;
	in.cvr_width = got.cvr_r.w;
	in.cvr_height = got.cvr_r.h;
	want = cvr_upgrade_choose_placement(&in);
	g_assert_true(want.place);
	g_assert_cmpint(want.candidate, ==, 1);
	g_assert_cmpint(got.cvr_r.x, ==, want.rect.x);
	g_assert_cmpint(got.cvr_r.y, ==, want.rect.y);
	g_assert_true(want.rect.y >= 60);

	quit_cleanly(child);
	check_cvr_saved_geometry(user_dir, got.cvr_r.x, got.cvr_r.y, 275, 232);

	XDeleteProperty(display, root_win,
			XInternAtom(display, "_NET_CURRENT_DESKTOP", False));
	XDeleteProperty(display, root_win,
			XInternAtom(display, "_NET_WORKAREA", False));
	XSync(display, False);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(root);
	g_free(root);
	g_free(user_dir);
}

int main(int argc, char **argv)
{
	int status;

	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("WAYLAND_DISPLAY");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/cvr-upgrade-e2e/eq-beside-main-right-of-eq",
			test_upgrade_eq_beside_main_right_of_eq);
	g_test_add_func("/cvr-upgrade-e2e/right-blocked-below-playlist",
			run_candidate_two_case);
	g_test_add_func("/cvr-upgrade-e2e/already-enabled-keeps-geometry",
			test_already_enabled_keeps_saved_geometry);
	g_test_add_func("/cvr-upgrade-e2e/fullscreen-skips-placement",
			test_fullscreen_skips_placement_override);
	g_test_add_func("/cvr-upgrade-e2e/scale-change-rescales-position",
			test_scale_change_rescales_cvr_position_not_skin_size);
	g_test_add_func("/cvr-upgrade-e2e/placement-supersedes-rescaled-coords",
			test_upgrade_supersedes_rescaled_stale_coords_with_workarea);
	status = g_test_run();
	return status;
}
