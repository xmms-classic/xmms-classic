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
#include "../libxmms/ctrlproto.h"
#include "../libxmms/xmmsctrl_internal.h"
#include <glib/gstdio.h>
#include <sys/wait.h>
#include <unistd.h>
#include <string.h>

typedef struct
{
	gint px, py;
	gint ex, ey;
	gboolean eq_vis;
	gint plx, ply, plw, plh;
	gboolean pl_vis;
} GroupLayout;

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

static void assert_no_overlap_with_group(const WinSet *s, gboolean main_vis,
					 gboolean eq_vis, gboolean pl_vis)
{
	WinRect wins[3] = { s->main_r, s->eq_r, s->pl_r };
	gboolean vis[3] = { main_vis, eq_vis, pl_vis };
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
	want = cvr_upgrade_choose_placement(&in);
	g_assert_true(want.place);
	g_assert_cmpint(want.candidate, ==, expected_candidate);
	g_assert_cmpint(got.cvr_r.x, ==, want.rect.x);
	g_assert_cmpint(got.cvr_r.y, ==, want.rect.y);
	if (want.clean)
		assert_no_overlap_with_group(&got, TRUE, layout->eq_vis,
					     layout->pl_vis);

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

static gboolean cover_raises_player(Display *d, Window player, WinSet *windows)
{
	Window root = DefaultRootWindow(d);
	Window cover = test_wait_for_window(d, "CoverViewerXP");
	Window parent = None, other, top = None, focus;
	const WinRect *rect = &windows->main_r;
	int x, y, revert;
	guint i;

	if (!player || !cover || !wait_stable_set(d, FALSE, FALSE, TRUE, windows))
		return FALSE;
	if (!XGetTransientForHint(d, cover, &parent) || parent != player)
	{
		g_test_message("Cover transient parent %#lx, expected player %#lx",
			       parent, player);
		return FALSE;
	}

	other = XCreateSimpleWindow(d, root, rect->x, rect->y, rect->w, rect->h,
				    0, 0, 0);
	XMapRaised(d, other);
	XSetInputFocus(d, other, RevertToParent, CurrentTime);
	XSetInputFocus(d, cover, RevertToParent, CurrentTime);
	for (i = 0; i < 100 && top != player; i++)
	{
		g_usleep(10000);
		XTranslateCoordinates(d, root, root, rect->x + rect->w / 2,
				      rect->y + rect->h / 2, &x, &y, &top);
	}
	XGetInputFocus(d, &focus, &revert);
	XDestroyWindow(d, other);
	if (top != player || focus != cover)
		g_test_message("Player raised: %d, cover focused: %d",
			       top == player, focus == cover);
	return top == player && focus == cover;
}

static Window recreate_player(Display *d, Window old)
{
	const gchar request[] = "xmms\0show_wm_decorations\0TRUE";
	g_autofree gpointer reply = NULL;
	guint32 length;
	guint i;

	if (!xmms_ctrl_client_request(0, CMD_CONFIG_SET, request, sizeof request,
				      &reply, &length) ||
	    length != sizeof(XmmsCtrlStatus) || !((XmmsCtrlStatus *) reply)->ok)
		return None;
	for (i = 0; i < WINDOW_WAIT_ATTEMPTS; i++)
	{
		Window player = test_find_mapped_window(d, DefaultRootWindow(d), "XMMS");

		if (player && player != old)
			return player;
		g_usleep(WINDOW_WAIT_DELAY_US);
	}
	return None;
}

static void test_already_enabled_keeps_saved_geometry(void)
{
	gchar *root = g_dir_make_tmp("xmms-cvr-up-already-XXXXXX", NULL);
	gchar *user_dir = g_build_filename(root, "profile", NULL);
	Display *display = open_test_display();
	Window player, replacement;
	gboolean raised, regrouped;
	WinSet got, recreated;
	ConfigFile *file;
	gint vw = 0, vh = 0, vx = 0, vy = 0;
	gboolean marker = FALSE;
	GPid child;

	write_user_config(user_dir,
		"[xmms]\n"
		"doublesize=FALSE\nskin_autoscale=FALSE\nskin_enlarge=FALSE\n"
		"skin_scale=0\nwindow_scale=1\nplayer_x=80\nplayer_y=70\n"
		"show_wm_decorations=FALSE\n"
		"playlist_visible=FALSE\nequalizer_visible=FALSE\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"[coverviewerxp]\ncoverviewerxp_default_applied=FALSE\n"
		"window_x=450\nwindow_y=260\nwindow_width=300\nwindow_height=280\n");
	child = spawn_player(root, user_dir);
	player = test_wait_for_window(display, "XMMS");
	raised = cover_raises_player(display, player, &got);
	replacement = recreate_player(display, player);
	regrouped = cover_raises_player(display, replacement, &recreated);
	quit_cleanly(child);
	g_assert_true(raised);
	g_assert_cmpuint(replacement, !=, None);
	g_assert_true(regrouped);
	g_assert_cmpint(got.cvr_r.x, ==, 450);
	g_assert_cmpint(got.cvr_r.y, ==, 260);
	g_assert_cmpint(got.cvr_r.w, ==, 300);
	g_assert_cmpint(got.cvr_r.h, ==, 280);
	g_assert_cmpint(recreated.cvr_r.x, ==, 450);
	g_assert_cmpint(recreated.cvr_r.y, ==, 260);
	g_assert_cmpint(recreated.cvr_r.w, ==, 300);
	g_assert_cmpint(recreated.cvr_r.h, ==, 280);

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

static void test_seeded_fullscreen_flag_ignored(void)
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
	g_assert_true(wait_stable_set(display, FALSE, TRUE, TRUE, &got));
	g_usleep(1200000);
	sample_windows(display, &got);

	g_assert_true(got.cvr_r.x != 380 || got.cvr_r.y != 220);
	g_assert_cmpint(got.cvr_r.w, ==, CVR_UPGRADE_SKIN_WIDTH);
	g_assert_cmpint(got.cvr_r.h, ==, CVR_UPGRADE_SKIN_HEIGHT);

	file = open_config(user_dir);
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_width", &vw));
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_height", &vh));
	xmms_cfg_free(file);
	g_assert_cmpint(vw, ==, CVR_UPGRADE_SKIN_WIDTH);
	g_assert_cmpint(vh, ==, CVR_UPGRADE_SKIN_HEIGHT);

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
	g_assert_cmpint(vw, ==, CVR_UPGRADE_SKIN_WIDTH);
	g_assert_cmpint(vh, ==, CVR_UPGRADE_SKIN_HEIGHT);

	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	test_remove_tree(root);
	g_free(root);
	g_free(user_dir);
}

static void test_hidden_main_places_and_sizes_cvr(void)
{
	gchar *root = g_dir_make_tmp("xmms-cvr-up-hidden-XXXXXX", NULL);
	gchar *user_dir = g_build_filename(root, "profile", NULL);
	Display *display = open_test_display();
	XWindowAttributes root_attrs;
	Window cover, parent = None;
	WinSet got;
	ConfigFile *file;
	gboolean flag = TRUE;
	gint vw = 0, vh = 0;
	GPid child;

	g_assert_true(XGetWindowAttributes(display, DefaultRootWindow(display),
					   &root_attrs));
	write_user_config(user_dir,
		"[xmms]\n"
		"doublesize=FALSE\nskin_autoscale=FALSE\nskin_enlarge=FALSE\n"
		"skin_scale=0\nwindow_scale=1\n"
		"player_visible=FALSE\nplayer_x=150\nplayer_y=140\n"
		"equalizer_visible=TRUE\nequalizer_x=150\nequalizer_y=256\n"
		"playlist_visible=TRUE\nplaylist_x=150\nplaylist_y=372\n"
		"playlist_width=300\nplaylist_height=232\n"
		"[coverviewerxp]\ncoverviewerxp_default_applied=FALSE\n"
		"window_x=1500\nwindow_y=900\n"
		"window_width=410\nwindow_height=330\n");
	child = spawn_player(root, user_dir);
	g_assert_true(wait_cvr_size(display, 275, 232));
	g_assert_true(wait_stable_set_vis(display, FALSE, TRUE, TRUE, TRUE,
					  &got));

	g_assert_false(got.main_r.visible);
	cover = test_wait_for_window(display, "CoverViewerXP");
	g_assert_false(XGetTransientForHint(display, cover, &parent));
	g_assert_cmpint(got.cvr_r.w, ==, 275);
	g_assert_cmpint(got.cvr_r.h, ==, 232);
	g_assert_cmpint(got.cvr_r.x, >=, 0);
	g_assert_cmpint(got.cvr_r.y, >=, 0);
	g_assert_cmpint(got.cvr_r.x + got.cvr_r.w, <=, root_attrs.width);
	g_assert_cmpint(got.cvr_r.y + got.cvr_r.h, <=, root_attrs.height);
	assert_no_overlap_with_group(&got, FALSE, TRUE, TRUE);

	quit_cleanly(child);
	file = open_config(user_dir);
	g_assert_true(xmms_cfg_read_boolean(file, CVR_DEFAULT_SECTION,
					    CVR_DEFAULT_MARKER_KEY, &flag));
	g_assert_true(flag);
	flag = TRUE;
	g_assert_true(xmms_cfg_read_boolean(file, "xmms", "player_visible",
					    &flag));
	g_assert_false(flag);
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_width",
					&vw));
	g_assert_true(xmms_cfg_read_int(file, CVR_DEFAULT_SECTION, "window_height",
					&vh));
	xmms_cfg_free(file);
	g_assert_cmpint(vw, ==, 275);
	g_assert_cmpint(vh, ==, 232);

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
	g_test_add_func("/cvr-upgrade-e2e/seeded-fullscreen-flag-ignored",
			test_seeded_fullscreen_flag_ignored);
	g_test_add_func("/cvr-upgrade-e2e/hidden-main-places-and-sizes-cvr",
			test_hidden_main_places_and_sizes_cvr);
	cvr_test_add_scale_cases();
	status = g_test_run();
	return status;
}
