/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <glib.h>

#include "window-regression-support.h"

static void test_startup_without_scale_history_preserves(void)
{
	const gchar *config =
		"[xmms]\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"save_window_positions=TRUE\n"
		"snap_windows=FALSE\n"
		"snap_distance=10\n"
		"player_x=40\nplayer_y=40\nplayer_visible=TRUE\n"
		"equalizer_x=40\nequalizer_y=156\nequalizer_visible=TRUE\n"
		"playlist_x=40\nplaylist_y=480\n"
		"playlist_width=300\nplaylist_height=120\n"
		"playlist_visible=TRUE\n"
		"skin_scale=2.0\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n"
		"auto_hide=FALSE\n"
		"window_x=700\nwindow_y=40\n"
		"window_width=250\nwindow_height=230\n";
	gchar *home = g_dir_make_tmp("xmms-no-scale-history-XXXXXX", NULL);
	Display *display = reg_open_display(NULL);
	Window wins[REG_COUNT];
	RegBox stable[REG_COUNT];
	GPid child;

	reg_write_config(home, config);
	child = reg_spawn(home, NULL);
	reg_find_windows(display, wins);
	reg_wait_stable(display, wins, stable);
	reg_quit(child);
	reg_assert_int(home, "xmms", "player_x", 40);
	reg_assert_int(home, "xmms", "player_y", 40);
	reg_assert_int(home, "xmms", "equalizer_x", 40);
	reg_assert_int(home, "xmms", "equalizer_y", 156);
	reg_assert_int(home, "xmms", "playlist_x", 40);
	reg_assert_int(home, "xmms", "playlist_y", 480);
	reg_assert_int(home, "coverviewerxp", "window_x", 700);
	reg_assert_int(home, "coverviewerxp", "window_y", 40);
	XCloseDisplay(display);
	test_remove_tree(home);
	g_free(home);
}

static void test_known_scale_resnaps_cover(void)
{
	const gchar *config =
		"[xmms]\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"save_window_positions=TRUE\n"
		"snap_windows=FALSE\n"
		"snap_distance=10\n"
		"player_x=20\nplayer_y=20\nplayer_visible=TRUE\n"
		"equalizer_x=20\nequalizer_y=136\nequalizer_visible=TRUE\n"
		"playlist_x=600\nplaylist_y=700\n"
		"playlist_width=275\nplaylist_height=116\n"
		"playlist_visible=TRUE\n"
		"skin_scale=2.0\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nwindow_scale=1\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n"
		"auto_hide=FALSE\n"
		"window_x=295\nwindow_y=20\n"
		"window_width=275\nwindow_height=232\n";
	gchar *home = g_dir_make_tmp("xmms-resnap-cover-XXXXXX", NULL);
	Display *display = reg_open_display(NULL);
	Window wins[REG_COUNT];
	RegBox want[REG_COUNT] = {
		{ 20, 20, 550, 232 },
		{ 20, 252, 550, 232 },
		{ 570, 20, 550, 464 },
		{ 600, 700, 550, 232 },
	};
	GPid child;

	reg_write_config(home, config);
	child = reg_spawn(home, NULL);
	reg_find_windows(display, wins);
	reg_wait_boxes(display, wins, want);
	reg_quit(child);
	reg_assert_int(home, "xmms", "player_x", 20);
	reg_assert_int(home, "xmms", "player_y", 20);
	reg_assert_int(home, "xmms", "equalizer_x", 20);
	reg_assert_int(home, "xmms", "equalizer_y", 252);
	reg_assert_int(home, "coverviewerxp", "window_x", 570);
	reg_assert_int(home, "coverviewerxp", "window_y", 20);
	XCloseDisplay(display);
	test_remove_tree(home);
	g_free(home);
}

static void test_reconnect_preserves_intended_all_scales(void)
{
	struct ScaleCase
	{
		gint scale, large_w, large_h, small_w, small_h;
		gint px, py, cx, cy;
	} cases[] = {
		{ 2, 1600, 1200, 800, 600, 900, 700, 900, 20 },
		{ 3, 2560, 1600, 1280, 1024, 1600, 700, 1600, 20 },
	};
	guint ci;

	for (ci = 0; ci < G_N_ELEMENTS(cases); ci++)
	{
		const struct ScaleCase *c = &cases[ci];
		gint s = c->scale;
		gint eq_y = c->py + 116 * s;
		gchar *home = g_dir_make_tmp("xmms-reconnect-scale-XXXXXX",
					     NULL);
		gchar *large_geom = g_strdup_printf("%dx%dx24", c->large_w,
						    c->large_h);
		gchar *small_geom = g_strdup_printf("%dx%dx24", c->small_w,
						    c->small_h);
		gchar *config = g_strdup_printf(
			"[xmms]\n"
			"enabled_gplugins=libcoverviewerxp.so\n"
			"save_window_positions=TRUE\n"
			"snap_windows=FALSE\n"
			"snap_distance=10\n"
			"player_x=%d\nplayer_y=%d\nplayer_visible=TRUE\n"
			"equalizer_x=%d\nequalizer_y=%d\n"
			"equalizer_visible=TRUE\n"
			"playlist_x=40\nplaylist_y=40\n"
			"playlist_width=275\nplaylist_height=116\n"
			"playlist_visible=TRUE\n"
			"skin_scale=%d.0\nskin_autoscale=FALSE\n"
			"skin_enlarge=FALSE\nwindow_scale=%d\n"
			"[coverviewerxp]\n"
			"coverviewerxp_default_applied=TRUE\n"
			"auto_hide=FALSE\n"
			"window_x=%d\nwindow_y=%d\n"
			"window_width=250\nwindow_height=230\n",
			c->px, c->py, c->px, eq_y, s, s, c->cx, c->cy);
		GPid large_pid = 0, small_pid = 0;
		gchar *large_name = NULL, *small_name = NULL;
		Display *large, *small;
		Window wins[REG_COUNT];
		RegBox want[REG_COUNT] = {
			{ c->px, c->py, 275 * s, 116 * s },
			{ c->px, eq_y, 275 * s, 116 * s },
			{ c->cx, c->cy, 250 * s, 230 * s },
			{ 40, 40, 275 * s, 116 * s },
		};
		RegBox stable[REG_COUNT];
		GPid child;
		gint value = 0;

		g_assert_true(test_start_xvfb(large_geom, &large_pid,
					      &large_name));
		g_assert_true(test_start_xvfb(small_geom, &small_pid,
					      &small_name));
		large = reg_open_display(large_name);
		small = reg_open_display(small_name);
		reg_write_config(home, config);
		g_free(config);

		child = reg_spawn(home, large_name);
		reg_find_windows(large, wins);
		reg_wait_boxes(large, wins, want);
		reg_quit(child);

		child = reg_spawn(home, small_name);
		reg_find_windows(small, wins);
		reg_wait_stable(small, wins, stable);
		reg_quit(child);
		reg_assert_int(home, "xmms", "player_x", c->px);
		reg_assert_int(home, "xmms", "player_y", c->py);
		reg_assert_int(home, "xmms", "equalizer_x", c->px);
		reg_assert_int(home, "xmms", "equalizer_y", eq_y);
		reg_assert_int(home, "coverviewerxp", "window_x", c->cx);
		reg_assert_int(home, "coverviewerxp", "window_y", c->cy);
		g_assert_true(reg_read_int(home, "xmms",
					   "player_recovery_x", &value));
		g_assert_true(reg_read_int(home, "xmms",
					   "equalizer_recovery_x", &value));
		g_assert_true(reg_read_int(home, "coverviewerxp",
					   "window_recovery_x", &value));

		child = reg_spawn(home, small_name);
		reg_find_windows(small, wins);
		reg_wait_stable(small, wins, stable);
		reg_quit(child);
		reg_assert_int(home, "xmms", "player_x", c->px);
		reg_assert_int(home, "xmms", "player_y", c->py);

		child = reg_spawn(home, large_name);
		reg_find_windows(large, wins);
		reg_wait_boxes(large, wins, want);
		reg_quit(child);
		reg_assert_int(home, "xmms", "player_x", c->px);
		reg_assert_int(home, "xmms", "player_y", c->py);
		reg_assert_no_int(home, "xmms", "player_recovery_x");
		reg_assert_no_int(home, "xmms", "equalizer_recovery_x");
		reg_assert_no_int(home, "coverviewerxp", "window_recovery_x");

		XCloseDisplay(small);
		XCloseDisplay(large);
		test_terminate_child_attempts(small_pid, 100, 20000);
		test_terminate_child_attempts(large_pid, 100, 20000);
		g_free(small_name);
		g_free(large_name);
		g_free(small_geom);
		g_free(large_geom);
		test_remove_tree(home);
		g_free(home);
	}
}

static void test_resnap_honours_unlinked_eq_and_shade(void)
{
	const gchar *config =
		"[xmms]\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"save_window_positions=TRUE\n"
		"snap_windows=FALSE\n"
		"snap_distance=10\n"
		"player_x=20\nplayer_y=136\nplayer_visible=TRUE\n"
		"player_shaded=TRUE\n"
		"equalizer_x=20\nequalizer_y=20\nequalizer_visible=TRUE\n"
		"eq_doublesize_linked=FALSE\n"
		"playlist_x=700\nplaylist_y=700\n"
		"playlist_width=275\nplaylist_height=116\n"
		"playlist_visible=TRUE\n"
		"skin_scale=2.0\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nwindow_scale=1\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n"
		"auto_hide=FALSE\n"
		"window_x=700\nwindow_y=200\n"
		"window_width=250\nwindow_height=230\n";
	gchar *home = g_dir_make_tmp("xmms-resnap-unlinked-XXXXXX", NULL);
	Display *display = reg_open_display(NULL);
	Window wins[REG_COUNT];
	RegBox want[REG_COUNT] = {
		{ 20, 136, 550, 28 },
		{ 20, 20, 275, 116 },
		{ 700, 200, 500, 460 },
		{ 700, 700, 550, 232 },
	};
	GPid child;

	reg_write_config(home, config);
	child = reg_spawn(home, NULL);
	reg_find_windows(display, wins);
	reg_wait_boxes(display, wins, want);
	reg_quit(child);
	reg_assert_int(home, "xmms", "player_x", 20);
	reg_assert_int(home, "xmms", "player_y", 136);
	reg_assert_int(home, "xmms", "equalizer_x", 20);
	reg_assert_int(home, "xmms", "equalizer_y", 20);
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
	g_test_add_func("/window-startup-scale/known-scale-resnaps-cover",
			test_known_scale_resnaps_cover);
	g_test_add_func("/window-startup-scale/reconnect-all-scales",
			test_reconnect_preserves_intended_all_scales);
	g_test_add_func("/window-startup-scale/resnap-unlinked-eq-shade",
			test_resnap_honours_unlinked_eq_and_shade);
	g_test_add_func("/window-startup-scale/without-scale-history",
			test_startup_without_scale_history_preserves);
	return g_test_run();
}
