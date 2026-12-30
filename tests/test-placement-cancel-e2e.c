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

#include "test-placement-cancel-support.h"
#include "ui-case-set.h"

static void test_first_run_drag_cancels_pending_layout(void)
{
	gchar *root = g_dir_make_tmp("xmms-pc-fresh-drag-XXXXXX", NULL);
	Display *d = open_display();
	Window wins[4];
	Box before, moved, final;
	GPid child = spawn_player(root, NULL);

	find_windows(d, wins);
	{
		gboolean measured = measure(d, wins[PL_IDX], &before);

		g_assert_true(measured);
	}
	motion(d, before.x + 60, before.y + 6);
	button(d, TRUE);
	motion(d, before.x + 100, before.y + 36);
	g_usleep(120000);
	button(d, FALSE);
	wait_stable(d, wins[PL_IDX], &moved);
	g_assert_cmpint(moved.x, ==, before.x + 40);
	g_assert_cmpint(moved.y, ==, before.y + 30);
	g_usleep(600000);
	wait_stable(d, wins[PL_IDX], &final);
	g_assert_true(same_box(&final, &moved));
	quit_cleanly(child);
	XCloseDisplay(d);
	test_remove_tree(root);
	g_free(root);
}

static void test_upgrade_drag_cancels_placement(void)
{
	gchar *root = g_dir_make_tmp("xmms-pc-drag-XXXXXX", NULL);
	gchar *dir = g_build_filename(root, "profile", NULL);
	gchar *cfg_text = upgrade_config();
	Display *d = open_display();
	Window wins[4];
	Box start, held, moved, final;
	GPid child;

	write_user_config(dir, cfg_text);
	g_free(cfg_text);
	child = spawn_player(root, dir);
	find_windows(d, wins);
	wait_stable(d, wins[CVR_IDX], &start);
	g_assert_cmpint(start.w, ==, 360);
	g_assert_cmpint(start.h, ==, 360);
	motion(d, start.x + 80, start.y + 10);
	button(d, TRUE);
	g_usleep(250000);
	wait_stable(d, wins[CVR_IDX], &held);
	g_assert_true(same_box(&held, &start));
	motion(d, start.x + 120, start.y + 40);
	g_usleep(150000);
	button(d, FALSE);
	wait_stable(d, wins[CVR_IDX], &moved);
	g_assert_cmpint(moved.x, ==, start.x + 40);
	g_assert_cmpint(moved.y, ==, start.y + 30);
	g_assert_cmpint(moved.w, ==, 360);
	g_assert_cmpint(moved.h, ==, 360);
	g_usleep(700000);
	wait_stable(d, wins[CVR_IDX], &final);
	g_assert_true(same_box(&final, &moved));
	quit_cleanly(child);
	XCloseDisplay(d);
	test_remove_tree(root);
	g_free(root);
	g_free(dir);
}

static void test_upgrade_resize_cancels_placement(void)
{
	gchar *root = g_dir_make_tmp("xmms-pc-resize-XXXXXX", NULL);
	gchar *dir = g_build_filename(root, "profile", NULL);
	gchar *cfg_text = upgrade_config();
	Display *d = open_display();
	Window wins[4];
	Box start, held, resized, final;
	GPid child;

	write_user_config(dir, cfg_text);
	g_free(cfg_text);
	child = spawn_player(root, dir);
	find_windows(d, wins);
	wait_stable(d, wins[CVR_IDX], &start);
	g_assert_cmpint(start.w, ==, 360);
	motion(d, start.x + start.w - 5, start.y + start.h - 5);
	button(d, TRUE);
	g_usleep(250000);
	wait_stable(d, wins[CVR_IDX], &held);
	assert_box(d, wins[CVR_IDX], &start, "resize press held");
	motion(d, start.x + start.w + 25, start.y + start.h + 24);
	g_usleep(100000);
	button(d, FALSE);
	wait_stable(d, wins[CVR_IDX], &resized);
	g_assert_cmpint(resized.x, ==, start.x);
	g_assert_cmpint(resized.y, ==, start.y);
	g_assert_cmpint(resized.w, >, start.w);
	g_assert_cmpint(resized.h, >, start.h);
	g_usleep(700000);
	wait_stable(d, wins[CVR_IDX], &final);
	g_assert_true(same_box(&final, &resized));
	quit_cleanly(child);
	XCloseDisplay(d);
	test_remove_tree(root);
	g_free(root);
	g_free(dir);
}

static void test_upgrade_shade_cancels_placement(void)
{
	gchar *root = g_dir_make_tmp("xmms-pc-shade-XXXXXX", NULL);
	gchar *dir = g_build_filename(root, "profile", NULL);
	gchar *cfg_text = upgrade_config();
	Display *d = open_display();
	Window wins[4];
	Box main_start, cvr_start, cvr_final;
	GPid child;

	write_user_config(dir, cfg_text);
	g_free(cfg_text);
	child = spawn_player(root, dir);
	find_windows(d, wins);
	wait_stable(d, wins[MAIN_IDX], &main_start);
	wait_stable(d, wins[CVR_IDX], &cvr_start);
	click_at(d, main_start.x + 258, main_start.y + 7);
	g_usleep(700000);
	wait_stable(d, wins[MAIN_IDX], &main_start);
	g_assert_cmpint(main_start.h, ==, 14);
	wait_stable(d, wins[CVR_IDX], &cvr_final);
	g_assert_true(same_box(&cvr_final, &cvr_start));
	quit_cleanly(child);
	XCloseDisplay(d);
	test_remove_tree(root);
	g_free(root);
	g_free(dir);
}

static void test_upgrade_scale_cancels_placement(void)
{
	gchar *root = g_dir_make_tmp("xmms-pc-scale-XXXXXX", NULL);
	gchar *dir = g_build_filename(root, "profile", NULL);
	gchar *cfg_text = upgrade_config();
	Display *d = open_display();
	Window wins[4];
	Box main_box, cvr_scaled, cvr_final;
	GPid child;
	guint attempt;

	write_user_config(dir, cfg_text);
	g_free(cfg_text);
	child = spawn_player(root, dir);
	find_windows(d, wins);
	send_ctrl_d(d, wins[MAIN_IDX]);
	for (attempt = 0; attempt < 100; attempt++)
	{
		if (measure(d, wins[MAIN_IDX], &main_box) &&
		    main_box.w == 550)
			break;
		g_usleep(10000);
	}
	g_assert_cmpint(main_box.w, ==, 550);
	wait_stable(d, wins[CVR_IDX], &cvr_scaled);
	g_assert_cmpint(cvr_scaled.w, ==, 550);
	g_assert_cmpint(cvr_scaled.h, ==, 464);
	g_usleep(700000);
	wait_stable(d, wins[CVR_IDX], &cvr_final);
	g_assert_true(same_box(&cvr_final, &cvr_scaled));
	quit_cleanly(child);
	XCloseDisplay(d);
	test_remove_tree(root);
	g_free(root);
	g_free(dir);
}

static void test_upgrade_playback_does_not_cancel(void)
{
	gchar *root = g_dir_make_tmp("xmms-pc-play-XXXXXX", NULL);
	gchar *dir = g_build_filename(root, "profile", NULL);
	gchar *cfg_text = upgrade_config();
	Display *d = open_display();
	Window wins[4];
	Box start, placed;
	GPid child;
	guint attempt;

	write_user_config(dir, cfg_text);
	g_free(cfg_text);
	child = spawn_player(root, dir);
	find_windows(d, wins);
	wait_stable(d, wins[CVR_IDX], &start);
	g_assert_cmpint(start.w, ==, 360);
	click_at(d, start.x + 40, start.y + start.h - 22);
	for (attempt = 0; attempt < 200; attempt++)
	{
		if (measure(d, wins[CVR_IDX], &placed) &&
		    placed.w == 275 && placed.h == 232)
			break;
		g_usleep(10000);
	}
	g_assert_cmpint(placed.w, ==, 275);
	g_assert_cmpint(placed.h, ==, 232);
	quit_cleanly(child);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(d);
	test_remove_tree(root);
	g_free(root);
	g_free(dir);
}

static void test_upgrade_maximize_cancels_placement(void)
{
	gchar *root = g_dir_make_tmp("xmms-pc-max-XXXXXX", NULL);
	gchar *dir = g_build_filename(root, "profile", NULL);
	gchar *path = g_build_filename(dir, "config", NULL);
	gchar *cfg_text = upgrade_config();
	Display *d = open_display();
	Window wins[4];
	Box start;
	ConfigFile *file;
	gint w = 0, h = 0;
	GPid child;

	write_user_config(dir, cfg_text);
	g_free(cfg_text);
	child = spawn_player(root, dir);
	find_windows(d, wins);
	wait_stable(d, wins[CVR_IDX], &start);
	click_at(d, start.x + start.w - 15, start.y + 6);
	g_usleep(700000);
	file = xmms_cfg_open_file(path);
	g_assert_nonnull(file);
	{
		gboolean got_w = read_cvr_dim(file, "window_width", &w);
		gboolean got_h = read_cvr_dim(file, "window_height", &h);

		g_assert_true(got_w);
		g_assert_true(got_h);
	}
	xmms_cfg_free(file);
	g_assert_cmpint(w, ==, 360);
	g_assert_cmpint(h, ==, 360);
	quit_cleanly(child);
	XCloseDisplay(d);
	test_remove_tree(root);
	g_free(root);
	g_free(dir);
	g_free(path);
}

static void test_upgrade_fullscreen_cancels_placement(void)
{
	gchar *root = g_dir_make_tmp("xmms-pc-full-XXXXXX", NULL);
	gchar *dir = g_build_filename(root, "profile", NULL);
	gchar *cfg_text = upgrade_config();
	Display *d = open_display();
	Window wins[4];
	Box start, final;
	KeyCode key;
	GPid child;

	write_user_config(dir, cfg_text);
	g_free(cfg_text);
	child = spawn_player(root, dir);
	find_windows(d, wins);
	wait_stable(d, wins[CVR_IDX], &start);
	g_assert_cmpint(start.w, ==, 360);
	g_assert_cmpint(start.h, ==, 360);
	click_at(d, start.x + 80, start.y + start.h / 2);
	g_usleep(100000);
	XSetInputFocus(d, wins[CVR_IDX], RevertToParent, CurrentTime);
	key = XKeysymToKeycode(d, XK_f);
	XTestFakeKeyEvent(d, key, True, CurrentTime);
	XTestFakeKeyEvent(d, key, False, CurrentTime);
	XSync(d, False);
	g_usleep(700000);
	wait_stable(d, wins[CVR_IDX], &final);
	g_assert_true(same_box(&final, &start));
	quit_cleanly(child);
	XCloseDisplay(d);
	test_remove_tree(root);
	g_free(root);
	g_free(dir);
}

int main(int argc, char **argv)
{
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("WAYLAND_DISPLAY");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_test_init(&argc, &argv, NULL);
	g_test_message("ui-case-set=%s", ui_case_set_name());
	g_test_add_func("/placement-cancel/first-run-drag",
			test_first_run_drag_cancels_pending_layout);
	g_test_add_func("/placement-cancel/upgrade-drag",
			test_upgrade_drag_cancels_placement);
	if (!ui_case_set_representative())
	{
		g_test_add_func("/placement-cancel/upgrade-resize",
				test_upgrade_resize_cancels_placement);
		g_test_add_func("/placement-cancel/upgrade-shade",
				test_upgrade_shade_cancels_placement);
		g_test_add_func("/placement-cancel/upgrade-scale",
				test_upgrade_scale_cancels_placement);
		g_test_add_func("/placement-cancel/upgrade-fullscreen",
				test_upgrade_fullscreen_cancels_placement);
		g_test_add_func("/placement-cancel/upgrade-playback",
				test_upgrade_playback_does_not_cancel);
		g_test_add_func("/placement-cancel/upgrade-maximize",
				test_upgrade_maximize_cancels_placement);
	}
	return g_test_run();
}
