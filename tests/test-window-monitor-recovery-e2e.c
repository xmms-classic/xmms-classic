/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <X11/keysym.h>
#include <glib.h>

#include "window-regression-support.h"

static const gchar *base_config =
	"[xmms]\n"
	"enabled_gplugins=libcoverviewerxp.so\n"
	"save_window_positions=TRUE\n"
	"snap_windows=FALSE\n"
	"snap_distance=10\n"
	"player_x=950\nplayer_y=764\nplayer_visible=TRUE\n"
	"equalizer_x=950\nequalizer_y=880\nequalizer_visible=TRUE\n"
	"playlist_x=40\nplaylist_y=40\n"
	"playlist_width=300\nplaylist_height=120\nplaylist_visible=TRUE\n"
	"skin_scale=1.0\nskin_autoscale=FALSE\n"
	"skin_enlarge=FALSE\nwindow_scale=1\n"
	"[coverviewerxp]\n"
	"coverviewerxp_default_applied=TRUE\n"
	"auto_hide=FALSE\n"
	"window_x=40\nwindow_y=700\n"
	"window_width=250\nwindow_height=230\n";

static void expected_large(RegBox out[REG_COUNT])
{
	out[REG_MAIN] = (RegBox) { 950, 764, 275, 116 };
	out[REG_EQ] = (RegBox) { 950, 880, 275, 116 };
	out[REG_PL] = (RegBox) { 40, 40, 300, 120 };
	out[REG_CVR] = (RegBox) { 40, 700, 250, 230 };
}

static void expected_small(RegBox out[REG_COUNT])
{
	out[REG_MAIN] = (RegBox) { 753, 477, 275, 116 };
	out[REG_EQ] = (RegBox) { 753, 593, 275, 116 };
	out[REG_PL] = (RegBox) { 40, 40, 300, 120 };
	out[REG_CVR] = (RegBox) { 40, 580, 250, 230 };
}

static void assert_recovered_intent(const gchar *home)
{
	reg_assert_int(home, "xmms", "player_x", 950);
	reg_assert_int(home, "xmms", "player_y", 764);
	reg_assert_int(home, "xmms", "player_recovery_x", 753);
	reg_assert_int(home, "xmms", "player_recovery_y", 477);
	reg_assert_int(home, "xmms", "equalizer_x", 950);
	reg_assert_int(home, "xmms", "equalizer_y", 880);
	reg_assert_int(home, "xmms", "equalizer_recovery_x", 753);
	reg_assert_int(home, "xmms", "equalizer_recovery_y", 593);
	reg_assert_int(home, "coverviewerxp", "window_x", 40);
	reg_assert_int(home, "coverviewerxp", "window_y", 700);
	reg_assert_int(home, "coverviewerxp", "window_recovery_x", 40);
	reg_assert_int(home, "coverviewerxp", "window_recovery_y", 580);
}

static void assert_restored_intent(const gchar *home)
{
	reg_assert_int(home, "xmms", "player_x", 950);
	reg_assert_int(home, "xmms", "player_y", 764);
	reg_assert_int(home, "xmms", "equalizer_x", 950);
	reg_assert_int(home, "xmms", "equalizer_y", 880);
	reg_assert_no_int(home, "xmms", "player_recovery_x");
	reg_assert_no_int(home, "xmms", "player_recovery_y");
	reg_assert_no_int(home, "xmms", "equalizer_recovery_x");
	reg_assert_no_int(home, "xmms", "equalizer_recovery_y");
	reg_assert_int(home, "coverviewerxp", "window_x", 40);
	reg_assert_int(home, "coverviewerxp", "window_y", 700);
	reg_assert_no_int(home, "coverviewerxp", "window_recovery_x");
	reg_assert_no_int(home, "coverviewerxp", "window_recovery_y");
}

static void test_disconnect_reconnect_restores_intended(void)
{
	gchar *home = g_dir_make_tmp("xmms-monitor-cycle-XXXXXX", NULL);
	GPid small_pid = 0;
	gchar *small_name = NULL;
	Display *large = reg_open_display(NULL);
	Display *small;
	Window wins[REG_COUNT];
	RegBox want[REG_COUNT];
	GPid child;

	g_assert_cmpint(DisplayWidth(large, DefaultScreen(large)), ==, 1280);
	g_assert_cmpint(DisplayHeight(large, DefaultScreen(large)), ==, 1024);
	reg_write_config(home, base_config);
	expected_large(want);
	child = reg_spawn(home, NULL);
	reg_find_windows(large, wins);
	reg_wait_boxes(large, wins, want);
	reg_quit(child);
	reg_assert_int(home, "xmms", "player_x", 950);
	reg_assert_int(home, "xmms", "player_y", 764);
	reg_assert_no_int(home, "xmms", "player_recovery_x");
	reg_assert_bool(home, "xmms", "player_relative", TRUE);
	reg_assert_int(home, "xmms", "player_rel_x", 950);
	reg_assert_int(home, "xmms", "player_rel_y", 764);
	reg_assert_int(home, "xmms", "player_hint_x", 950);
	reg_assert_int(home, "xmms", "player_hint_y", 764);
	{
		gchar *monitor = reg_read_string(home, "xmms", "player_monitor");

		g_assert_cmpstr(monitor, ==, "screen");
		g_free(monitor);
	}

	g_assert_true(test_start_xvfb("800x600x24", &small_pid, &small_name));
	small = reg_open_display(small_name);
	expected_small(want);
	child = reg_spawn(home, small_name);
	reg_find_windows(small, wins);
	reg_wait_boxes(small, wins, want);
	reg_quit(child);
	assert_recovered_intent(home);

	child = reg_spawn(home, small_name);
	reg_find_windows(small, wins);
	reg_wait_boxes(small, wins, want);
	reg_quit(child);
	assert_recovered_intent(home);

	expected_large(want);
	child = reg_spawn(home, NULL);
	reg_find_windows(large, wins);
	reg_wait_boxes(large, wins, want);
	reg_quit(child);
	assert_restored_intent(home);

	XCloseDisplay(small);
	XCloseDisplay(large);
	test_terminate_child_attempts(small_pid, 100, 20000);
	g_free(small_name);
	test_remove_tree(home);
	g_free(home);
}

static void send_ctrl_d(Display *display, Window window)
{
	KeyCode control = XKeysymToKeycode(display, XK_Control_L);
	KeyCode d = XKeysymToKeycode(display, XK_d);

	XSetInputFocus(display, window, RevertToParent, CurrentTime);
	XTestFakeKeyEvent(display, control, True, CurrentTime);
	XTestFakeKeyEvent(display, d, True, CurrentTime);
	XTestFakeKeyEvent(display, d, False, CurrentTime);
	XTestFakeKeyEvent(display, control, False, CurrentTime);
	XSync(display, False);
}

static void drag_pointer(Display *display, const RegBox *start,
			 gint dx, gint dy)
{
	test_fake_pointer(display, start->x + 20, start->y + 6);
	g_usleep(100000);
	test_fake_button(display, 1, TRUE);
	g_usleep(150000);
	test_fake_pointer(display, start->x + 20 + dx, start->y + 6 + dy);
	g_usleep(250000);
	test_fake_button(display, 1, FALSE);
}

static void test_new_placement_supersedes_intended(void)
{
	gchar *home = g_dir_make_tmp("xmms-monitor-move-XXXXXX", NULL);
	GPid small_pid = 0;
	gchar *small_name = NULL;
	Display *large = reg_open_display(NULL);
	Display *small;
	Window wins[REG_COUNT];
	RegBox want[REG_COUNT], moved[REG_COUNT];
	GPid child;

	reg_write_config(home, base_config);
	expected_large(want);
	child = reg_spawn(home, NULL);
	reg_find_windows(large, wins);
	reg_wait_boxes(large, wins, want);
	reg_quit(child);

	g_assert_true(test_start_xvfb("800x600x24", &small_pid, &small_name));
	small = reg_open_display(small_name);
	expected_small(want);
	child = reg_spawn(home, small_name);
	reg_find_windows(small, wins);
	reg_wait_boxes(small, wins, want);
	drag_pointer(small, &want[REG_MAIN], 300 - 753, 300 - 477);
	memcpy(moved, want, sizeof (moved));
	moved[REG_MAIN].x = 300;
	moved[REG_MAIN].y = 300;
	moved[REG_EQ].x = 300;
	moved[REG_EQ].y = 416;
	reg_wait_boxes(small, wins, moved);
	reg_quit(child);
	reg_assert_int(home, "xmms", "player_x", 300);
	reg_assert_int(home, "xmms", "player_y", 300);
	reg_assert_int(home, "xmms", "equalizer_x", 300);
	reg_assert_int(home, "xmms", "equalizer_y", 416);
	reg_assert_no_int(home, "xmms", "player_recovery_x");
	reg_assert_no_int(home, "xmms", "equalizer_recovery_x");

	moved[REG_PL] = (RegBox) { 40, 40, 300, 120 };
	moved[REG_CVR] = (RegBox) { 40, 700, 250, 230 };
	child = reg_spawn(home, NULL);
	reg_find_windows(large, wins);
	reg_wait_boxes(large, wins, moved);
	reg_quit(child);
	reg_assert_int(home, "xmms", "player_x", 300);
	reg_assert_int(home, "xmms", "player_y", 300);
	reg_assert_no_int(home, "xmms", "player_recovery_x");
	reg_assert_int(home, "coverviewerxp", "window_x", 40);
	reg_assert_int(home, "coverviewerxp", "window_y", 700);

	XCloseDisplay(small);
	XCloseDisplay(large);
	test_terminate_child_attempts(small_pid, 100, 20000);
	g_free(small_name);
	test_remove_tree(home);
	g_free(home);
}

static void test_monitor_metadata_relative_and_absolute(void)
{
	const gchar *relative_config =
		"[xmms]\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"save_window_positions=TRUE\n"
		"snap_windows=FALSE\n"
		"player_x=200\nplayer_y=200\n"
		"player_visible=TRUE\n"
		"player_monitor=screen\n"
		"player_relative=TRUE\n"
		"player_rel_x=900\nplayer_rel_y=700\n"
		"player_hint_x=200\nplayer_hint_y=200\n"
		"equalizer_x=1000\nequalizer_y=40\nequalizer_visible=TRUE\n"
		"playlist_x=40\nplaylist_y=40\n"
		"playlist_width=300\nplaylist_height=120\nplaylist_visible=TRUE\n"
		"skin_scale=1.0\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nwindow_scale=1\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n"
		"window_x=40\nwindow_y=400\n"
		"window_width=250\nwindow_height=230\n";
	const gchar *absolute_config =
		"[xmms]\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"save_window_positions=TRUE\n"
		"snap_windows=FALSE\n"
		"player_x=200\nplayer_y=200\n"
		"player_visible=TRUE\n"
		"player_monitor=HDMI-9\n"
		"player_relative=TRUE\n"
		"player_rel_x=900\nplayer_rel_y=700\n"
		"player_hint_x=200\nplayer_hint_y=200\n"
		"equalizer_x=1000\nequalizer_y=40\nequalizer_visible=TRUE\n"
		"playlist_x=40\nplaylist_y=40\n"
		"playlist_width=300\nplaylist_height=120\nplaylist_visible=TRUE\n"
		"skin_scale=1.0\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nwindow_scale=1\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n"
		"window_x=40\nwindow_y=400\n"
		"window_width=250\nwindow_height=230\n";
	gchar *home = g_dir_make_tmp("xmms-monitor-meta-XXXXXX", NULL);
	Display *display = reg_open_display(NULL);
	Window wins[REG_COUNT];
	RegBox want[REG_COUNT] = {
		{ 900, 700, 275, 116 },
		{ 1000, 40, 275, 116 },
		{ 40, 400, 250, 230 },
		{ 40, 40, 300, 120 },
	};
	GPid child;

	reg_write_config(home, relative_config);
	child = reg_spawn(home, NULL);
	reg_find_windows(display, wins);
	reg_wait_boxes(display, wins, want);
	reg_quit(child);
	reg_assert_int(home, "xmms", "player_x", 900);
	reg_assert_int(home, "xmms", "player_y", 700);
	reg_assert_bool(home, "xmms", "player_relative", TRUE);
	reg_assert_int(home, "xmms", "player_rel_x", 900);
	reg_assert_int(home, "xmms", "player_rel_y", 700);

	reg_write_config(home, absolute_config);
	want[REG_MAIN] = (RegBox) { 200, 200, 275, 116 };
	child = reg_spawn(home, NULL);
	reg_find_windows(display, wins);
	reg_wait_boxes(display, wins, want);
	reg_quit(child);
	reg_assert_int(home, "xmms", "player_x", 200);
	reg_assert_int(home, "xmms", "player_y", 200);

	XCloseDisplay(display);
	test_remove_tree(home);
	g_free(home);
}

static void test_scale_toggle_during_recovery_preserves_intended(void)
{
	gchar *home = g_dir_make_tmp("xmms-monitor-scale-XXXXXX", NULL);
	GPid small_pid = 0;
	gchar *small_name = NULL;
	Display *large = reg_open_display(NULL);
	Display *small;
	Window wins[REG_COUNT];
	RegBox want[REG_COUNT], stable[REG_COUNT];
	GPid child;

	reg_write_config(home, base_config);
	expected_large(want);
	child = reg_spawn(home, NULL);
	reg_find_windows(large, wins);
	reg_wait_boxes(large, wins, want);
	reg_quit(child);

	g_assert_true(test_start_xvfb("800x600x24", &small_pid, &small_name));
	small = reg_open_display(small_name);
	expected_small(want);
	child = reg_spawn(home, small_name);
	reg_find_windows(small, wins);
	reg_wait_boxes(small, wins, want);
	send_ctrl_d(small, wins[REG_MAIN]);
	reg_wait_stable(small, wins, stable);
	reg_quit(child);
	reg_assert_int(home, "xmms", "player_x", 950);
	reg_assert_int(home, "xmms", "player_y", 764);
	reg_assert_int(home, "xmms", "equalizer_x", 950);
	reg_assert_int(home, "xmms", "equalizer_y", 996);
	reg_assert_int(home, "coverviewerxp", "window_x", 40);
	reg_assert_int(home, "coverviewerxp", "window_y", 700);
	{
		gint value = 0;

		g_assert_true(reg_read_int(home, "xmms",
					   "player_recovery_x", &value));
		g_assert_true(reg_read_int(home, "xmms",
					   "equalizer_recovery_x", &value));
		g_assert_true(reg_read_int(home, "coverviewerxp",
					   "window_recovery_x", &value));
	}

	child = reg_spawn(home, small_name);
	reg_find_windows(small, wins);
	reg_wait_stable(small, wins, stable);
	g_assert_cmpint(stable[REG_MAIN].width, ==, 550);
	g_assert_cmpint(stable[REG_MAIN].height, ==, 232);
	g_assert_cmpint(stable[REG_EQ].width, ==, 550);
	g_assert_cmpint(stable[REG_EQ].height, ==, 232);
	g_assert_cmpint(stable[REG_EQ].x, ==, stable[REG_MAIN].x);
	g_assert_cmpint(stable[REG_EQ].y,
			==, stable[REG_MAIN].y + stable[REG_MAIN].height);
	reg_quit(child);
	reg_assert_int(home, "xmms", "player_x", 950);
	reg_assert_int(home, "xmms", "player_y", 764);
	reg_assert_int(home, "xmms", "equalizer_x", 950);
	reg_assert_int(home, "xmms", "equalizer_y", 996);
	reg_assert_int(home, "coverviewerxp", "window_x", 40);
	reg_assert_int(home, "coverviewerxp", "window_y", 700);
	{
		gint value = 0;

		g_assert_true(reg_read_int(home, "xmms",
					   "player_recovery_x", &value));
		g_assert_true(reg_read_int(home, "xmms",
					   "equalizer_recovery_x", &value));
		g_assert_true(reg_read_int(home, "coverviewerxp",
					   "window_recovery_x", &value));
	}

	XCloseDisplay(small);
	XCloseDisplay(large);
	test_terminate_child_attempts(small_pid, 100, 20000);
	g_free(small_name);
	test_remove_tree(home);
	g_free(home);
}

static void test_recovery_preserves_intended_all_scales(void)
{
	gint scale;

	for (scale = 2; scale <= 3; scale++)
	{
		gchar *home = g_dir_make_tmp("xmms-monitor-scale-all-XXXXXX",
					     NULL);
		gint eq_y = 100 + 116 * scale;
		gint cover_y = 100 + 232 * scale;
		gchar *config = g_strdup_printf(
			"[xmms]\n"
			"enabled_gplugins=libcoverviewerxp.so\n"
			"save_window_positions=TRUE\n"
			"snap_windows=FALSE\n"
			"snap_distance=10\n"
			"player_x=-800\nplayer_y=100\n"
			"player_visible=TRUE\n"
			"equalizer_x=-800\nequalizer_y=%d\n"
			"equalizer_visible=TRUE\n"
			"playlist_x=400\nplaylist_y=40\n"
			"playlist_width=300\nplaylist_height=120\n"
			"playlist_visible=TRUE\n"
			"skin_scale=%d.0\nskin_autoscale=FALSE\n"
			"skin_enlarge=FALSE\nwindow_scale=%d\n"
			"[coverviewerxp]\n"
			"coverviewerxp_default_applied=TRUE\n"
			"auto_hide=FALSE\n"
			"window_x=-800\nwindow_y=%d\n"
			"window_width=250\nwindow_height=230\n",
			eq_y, scale, scale, cover_y);
		Display *display = reg_open_display(NULL);
		Window wins[REG_COUNT];
		RegBox stable[REG_COUNT];
		GPid child;
		gint value = 0;

		reg_write_config(home, config);
		g_free(config);
		child = reg_spawn(home, NULL);
		reg_find_windows(display, wins);
		reg_wait_stable(display, wins, stable);
		reg_quit(child);
		reg_assert_int(home, "xmms", "player_x", -800);
		reg_assert_int(home, "xmms", "player_y", 100);
		reg_assert_int(home, "xmms", "equalizer_x", -800);
		reg_assert_int(home, "xmms", "equalizer_y", eq_y);
		reg_assert_int(home, "coverviewerxp", "window_x", -800);
		reg_assert_int(home, "coverviewerxp", "window_y", cover_y);
		g_assert_true(reg_read_int(home, "xmms",
					   "player_recovery_x", &value));
		g_assert_true(reg_read_int(home, "xmms",
					   "equalizer_recovery_x", &value));
		g_assert_true(reg_read_int(home, "coverviewerxp",
					   "window_recovery_x", &value));

		child = reg_spawn(home, NULL);
		reg_find_windows(display, wins);
		reg_wait_stable(display, wins, stable);
		reg_quit(child);
		reg_assert_int(home, "xmms", "player_x", -800);
		reg_assert_int(home, "xmms", "player_y", 100);
		reg_assert_int(home, "xmms", "equalizer_x", -800);
		reg_assert_int(home, "xmms", "equalizer_y", eq_y);
		reg_assert_int(home, "coverviewerxp", "window_x", -800);
		reg_assert_int(home, "coverviewerxp", "window_y", cover_y);
		XCloseDisplay(display);
		test_remove_tree(home);
		g_free(home);
	}
}

int main(int argc, char **argv)
{
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("WAYLAND_DISPLAY");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/window-monitor-recovery/disconnect-reconnect-restores",
			test_disconnect_reconnect_restores_intended);
	g_test_add_func("/window-monitor-recovery/new-placement-supersedes",
			test_new_placement_supersedes_intended);
	g_test_add_func("/window-monitor-recovery/scale-toggle-recovery",
			test_scale_toggle_during_recovery_preserves_intended);
	g_test_add_func("/window-monitor-recovery/preserves-intended-all-scales",
			test_recovery_preserves_intended_all_scales);
	g_test_add_func("/window-monitor-recovery/metadata-relative-absolute",
			test_monitor_metadata_relative_and_absolute);
	return g_test_run();
}
