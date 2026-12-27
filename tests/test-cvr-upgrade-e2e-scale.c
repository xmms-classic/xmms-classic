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

#include <X11/extensions/XTest.h>
#include <glib.h>

#include "test-cvr-upgrade-e2e.h"
#include <glib/gstdio.h>
#include <unistd.h>
#include <string.h>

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
	g_assert_true(wait_cvr_size(display, 600, 580));
	g_assert_true(wait_stable_set(display, FALSE, FALSE, TRUE, &got));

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


static WinRect settled_cover(Display *d)
{
	WinSet windows;

	g_assert_true(wait_stable_set(d, FALSE, FALSE, TRUE, &windows));
	return windows.cvr_r;
}

static WinRect drag_titlebar(Display *d, WinRect from, gint x, gint dx, gint dy)
{
	test_fake_pointer(d, from.x + x, from.y + 6);
	test_fake_button(d, 1, TRUE);
	/* dock_move_press queries the live pointer for the drag offset. */
	settled_cover(d);
	test_fake_pointer(d, from.x + x + dx, from.y + 6 + dy);
	return settled_cover(d);
}

static void test_interrupted_titlebar_move(void)
{
	gchar *root = g_dir_make_tmp("xmms-cvr-move-XXXXXX", NULL);
	gchar *user_dir = g_build_filename(root, "profile", NULL);
	Display *d = open_test_display();
	Window cover;
	WinRect start, dragged, hover, recovered, released;
	GPid child;

	write_user_config(user_dir,
		"[xmms]\nwindow_scale=1\nskin_autoscale=FALSE\nskin_scale=1.0\n"
		"snap_windows=FALSE\nplayer_visible=TRUE\nplayer_x=50\nplayer_y=60\n"
		"playlist_visible=FALSE\nequalizer_visible=FALSE\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n"
		"window_x=400\nwindow_y=240\nwindow_width=300\nwindow_height=290\n");
	child = spawn_player(root, user_dir);
	start = settled_cover(d);
	cover = test_wait_for_window(d, "CoverViewerXP");
	dragged = drag_titlebar(d, start, 80, 40, 30);

	/* Unmapping breaks the implicit pointer grab. The root gets ButtonRelease. */
	XUnmapWindow(d, cover);
	test_fake_button(d, 1, FALSE);
	XMapRaised(d, cover);
	XSync(d, False);
	test_fake_pointer(d, dragged.x + 140, dragged.y + 66);
	hover = settled_cover(d);

	recovered = drag_titlebar(d, hover, 160, -30, 20);
	test_fake_button(d, 1, FALSE);
	test_fake_pointer(d, recovered.x + 90, recovered.y + 60);
	released = settled_cover(d);
	quit_cleanly(child);
	XCloseDisplay(d);
	test_remove_tree(root);
	g_free(root);
	g_free(user_dir);

	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_cmpint(dragged.x, ==, start.x + 40);
	g_assert_cmpint(dragged.y, ==, start.y + 30);
	g_assert_cmpint(hover.x, ==, dragged.x);
	g_assert_cmpint(hover.y, ==, dragged.y);
	g_assert_cmpint(recovered.x, ==, hover.x - 30);
	g_assert_cmpint(recovered.y, ==, hover.y + 20);
	g_assert_true(rects_equal(&released, &recovered));
}

static WinRect drag_titlebar_fast(Display *d, WinRect from, gint x, gint dx,
				  gint dy)
{
	test_fake_pointer(d, from.x + x, from.y + 6);
	XTestFakeButtonEvent(d, 1, True, CurrentTime);
	XTestFakeMotionEvent(d, -1, from.x + x + dx, from.y + 6 + dy,
			     CurrentTime);
	XSync(d, False);
	return settled_cover(d);
}

static void test_titlebar_drag_scales(void)
{
	gint scale;

	for (scale = 1; scale <= 3; scale++)
	{
		gchar *root = g_dir_make_tmp("xmms-cvr-drag-XXXXXX", NULL);
		gchar *user_dir = g_build_filename(root, "profile", NULL);
		gchar *cfg_text = g_strdup_printf(
			"[xmms]\n"
			"window_scale=%d\nskin_autoscale=FALSE\n"
			"skin_enlarge=FALSE\nskin_scale=%d.0\n"
			"snap_windows=FALSE\nplayer_visible=TRUE\nplayer_x=50\nplayer_y=60\n"
			"playlist_visible=FALSE\nequalizer_visible=FALSE\n"
			"enabled_gplugins=libcoverviewerxp.so\n"
			"[coverviewerxp]\ncoverviewerxp_default_applied=TRUE\n"
			"window_x=300\nwindow_y=450\n"
			"window_width=250\nwindow_height=230\n",
			scale, scale);
		Display *d = open_test_display();
		WinSet got;
		WinRect start, slow, fast, settled;
		GPid child;

		write_user_config(user_dir, cfg_text);
		g_free(cfg_text);
		child = spawn_player(root, user_dir);
		g_assert_true(wait_stable_set_vis(d, TRUE, FALSE, FALSE, TRUE,
						  &got));
		start = got.cvr_r;
		slow = drag_titlebar(d, start, 40, 40, 30);
		g_assert_cmpint(slow.x, ==, start.x + 40);
		g_assert_cmpint(slow.y, ==, start.y + 30);
		test_fake_button(d, 1, FALSE);
		settled = settled_cover(d);
		g_assert_true(rects_equal(&slow, &settled));
		fast = drag_titlebar_fast(d, slow, 60, -40, -30);
		g_assert_cmpint(fast.x, ==, slow.x - 40);
		g_assert_cmpint(fast.y, ==, slow.y - 30);
		test_fake_button(d, 1, FALSE);
		settled = settled_cover(d);
		g_assert_true(rects_equal(&fast, &settled));
		g_assert_cmpint(test_unexpected_x_error, ==, 0);
		quit_cleanly(child);
		XCloseDisplay(d);
		test_remove_tree(root);
		g_free(root);
		g_free(user_dir);
	}
}

void cvr_test_add_scale_cases(void)
{
	g_test_add_func("/cvr-upgrade-e2e/interrupted-titlebar-move",
			test_interrupted_titlebar_move);
	g_test_add_func("/cvr-upgrade-e2e/titlebar-drag-scales",
			test_titlebar_drag_scales);
	g_test_add_func("/cvr-upgrade-e2e/scale-change-rescales-position",
			test_scale_change_rescales_cvr_position_not_skin_size);
	g_test_add_func("/cvr-upgrade-e2e/placement-supersedes-rescaled-coords",
			test_upgrade_supersedes_rescaled_stale_coords_with_workarea);
}
