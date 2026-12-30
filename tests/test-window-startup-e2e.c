/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <glib.h>

#include "window-regression-support.h"
#include "ui-case-set.h"

#define SCREEN_W 2560
#define SCREEN_H 1440

static gchar *config_text(gint scale, const gchar *player_xy,
			  const gchar *equalizer_xy, const gchar *playlist,
			  const gchar *cover)
{
	return g_strdup_printf(
		"[xmms]\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"save_window_positions=TRUE\n"
		"snap_windows=FALSE\n"
		"snap_distance=10\n"
		"eq_doublesize_linked=TRUE\n"
		"%s%s%s"
		"player_visible=TRUE\n"
		"equalizer_visible=TRUE\n"
		"playlist_visible=TRUE\n"
		"skin_scale=%d.0\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nwindow_scale=%d\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n"
		"auto_hide=FALSE\n%s",
		player_xy, equalizer_xy, playlist,
		scale, scale, cover);
}

static gchar *slot(const gchar *prefix, const gchar *x, const gchar *y)
{
	return g_strdup_printf("%s_x=%s\n%s_y=%s\n", prefix, x, prefix, y);
}

static gchar *playlist_slot(const gchar *x, const gchar *y,
			    const gchar *w, const gchar *h)
{
	return g_strdup_printf(
		"playlist_x=%s\nplaylist_y=%s\n"
		"playlist_width=%s\nplaylist_height=%s\n",
		x, y, w, h);
}

static gchar *cover_slot(const gchar *x, const gchar *y,
			 const gchar *w, const gchar *h)
{
	return g_strdup_printf(
		"window_x=%s\nwindow_y=%s\n"
		"window_width=%s\nwindow_height=%s\n",
		x, y, w, h);
}

static gboolean box_accessible(const RegBox *box, gint scale)
{
	gint drag_x = box->x + 15 * scale;
	gint drag_w = box->width - (15 + 31) * scale;
	gint drag_h = 14 * scale;
	gint x0 = MAX(drag_x, 0);
	gint x1 = MIN(drag_x + drag_w, SCREEN_W);
	gint y0 = MAX(box->y, 0);
	gint y1 = MIN(box->y + drag_h, SCREEN_H);

	return x1 - x0 >= 32 * scale &&
		y1 - y0 >= (drag_h + 1) / 2;
}

static void assert_safe_placement(const RegBox *box, const RegBox valid[3],
				  gint scale)
{
	gint i;

	g_assert_cmpint(box->width, ==, 275 * scale);
	g_assert_cmpint(box->height, ==, 116 * scale);
	g_assert_cmpint(box->x, >=, 0);
	g_assert_cmpint(box->y, >=, 0);
	g_assert_cmpint(box->x + box->width, <=, SCREEN_W);
	g_assert_cmpint(box->y + box->height, <=, SCREEN_H);
	g_assert_true(box_accessible(box, scale));
	for (i = 0; i < 3; i++)
		g_assert_false(reg_rects_overlap(box, &valid[i]));
}

static void expected_custom(gint scale, RegBox out[REG_COUNT])
{
	out[REG_MAIN] = (RegBox) { 40, 40, 275 * scale, 116 * scale };
	out[REG_EQ] = (RegBox) { 900, 40, 275 * scale, 116 * scale };
	out[REG_PL] = (RegBox) { 40, 450, 400 * scale, 200 * scale };
	out[REG_CVR] = (RegBox) { 1300, 450, 260 * scale, 230 * scale };
}

static gchar *custom_config(gint scale)
{
	gchar *player = slot("player", "40", "40");
	gchar *eq = slot("equalizer", "900", "40");
	gchar *pl = playlist_slot("40", "450", "400", "200");
	gchar *cover = cover_slot("1300", "450", "260", "230");
	gchar *cfg = config_text(scale, player, eq, pl, cover);

	g_free(player);
	g_free(eq);
	g_free(pl);
	g_free(cover);
	return cfg;
}

static void test_existing_session_preserves_coordinates(void)
{
	gint scale;

	for (scale = 1; scale <= ui_case_scale_limit(); scale++)
	{
		gchar *home = g_dir_make_tmp("xmms-startup-keep-XXXXXX", NULL);
		gchar *cfg = custom_config(scale);
		Display *display = reg_open_display(NULL);
		Window wins[REG_COUNT];
		RegBox want[REG_COUNT];
		GPid child;

		reg_write_config(home, cfg);
		g_free(cfg);
		expected_custom(scale, want);
		child = reg_spawn(home, NULL);
		reg_find_windows(display, wins);
		reg_wait_boxes(display, wins, want);
		reg_quit(child);
		reg_assert_int(home, "xmms", "player_x", 40);
		reg_assert_int(home, "xmms", "player_y", 40);
		reg_assert_int(home, "xmms", "equalizer_x", 900);
		reg_assert_int(home, "xmms", "equalizer_y", 40);
		reg_assert_int(home, "xmms", "playlist_x", 40);
		reg_assert_int(home, "xmms", "playlist_y", 450);
		reg_assert_int(home, "xmms", "playlist_width", 400);
		reg_assert_int(home, "xmms", "playlist_height", 200);
		reg_assert_int(home, "xmms", "window_scale", scale);
		reg_assert_int(home, "coverviewerxp", "window_x", 1300);
		reg_assert_int(home, "coverviewerxp", "window_y", 450);
		reg_assert_int(home, "coverviewerxp", "window_width", 260);
		reg_assert_int(home, "coverviewerxp", "window_height", 230);
		child = reg_spawn(home, NULL);
		reg_find_windows(display, wins);
		reg_wait_boxes(display, wins, want);
		reg_quit(child);
		XCloseDisplay(display);
		test_remove_tree(home);
		g_free(home);
	}
}

static void test_negative_coordinates_preserved(void)
{
	gint scale;

	for (scale = 1; scale <= ui_case_scale_limit(); scale++)
	{
		gchar *home = g_dir_make_tmp("xmms-startup-neg-XXXXXX", NULL);
		gchar *player = slot("player", "-20", "-5");
		gchar *eq = slot("equalizer", "900", "40");
		gchar *pl = playlist_slot("40", "450", "400", "200");
		gchar *cover = cover_slot("1300", "450", "260", "230");
		gchar *cfg = config_text(scale, player, eq, pl, cover);
		Display *display = reg_open_display(NULL);
		Window wins[REG_COUNT];
		RegBox want[REG_COUNT];
		GPid child;

		g_free(player);
		g_free(eq);
		g_free(pl);
		g_free(cover);
		reg_write_config(home, cfg);
		g_free(cfg);
		expected_custom(scale, want);
		want[REG_MAIN].x = -20;
		want[REG_MAIN].y = -5;
		child = reg_spawn(home, NULL);
		reg_find_windows(display, wins);
		reg_wait_boxes(display, wins, want);
		reg_quit(child);
		reg_assert_int(home, "xmms", "player_x", -20);
		reg_assert_int(home, "xmms", "player_y", -5);
		child = reg_spawn(home, NULL);
		reg_find_windows(display, wins);
		reg_wait_boxes(display, wins, want);
		reg_quit(child);
		XCloseDisplay(display);
		test_remove_tree(home);
		g_free(home);
	}
}

static void test_malformed_coordinates_recover_safely(void)
{
	gint scale;

	for (scale = 1; scale <= ui_case_scale_limit(); scale++)
	{
		gchar *home = g_dir_make_tmp("xmms-startup-badxy-XXXXXX", NULL);
		gchar *player = slot("player", "oops", "120");
		gchar *eq = slot("equalizer", "900", "40");
		gchar *pl = playlist_slot("40", "450", "400", "200");
		gchar *cover = cover_slot("1300", "450", "260", "230");
		gchar *cfg = config_text(scale, player, eq, pl, cover);
		Display *display = reg_open_display(NULL);
		Window wins[REG_COUNT];
		RegBox want[REG_COUNT], got[REG_COUNT], valid[3];
		GPid child;

		g_free(player);
		g_free(eq);
		g_free(pl);
		g_free(cover);
		reg_write_config(home, cfg);
		g_free(cfg);
		expected_custom(scale, want);
		valid[0] = want[REG_EQ];
		valid[1] = want[REG_PL];
		valid[2] = want[REG_CVR];
		child = reg_spawn(home, NULL);
		reg_find_windows(display, wins);
		reg_wait_stable(display, wins, got);
		g_assert_true(reg_same_box(&got[REG_EQ], &want[REG_EQ]));
		g_assert_true(reg_same_box(&got[REG_PL], &want[REG_PL]));
		g_assert_true(reg_same_box(&got[REG_CVR], &want[REG_CVR]));
		assert_safe_placement(&got[REG_MAIN], valid, scale);
		reg_quit(child);
		reg_assert_int(home, "xmms", "player_x", got[REG_MAIN].x);
		reg_assert_int(home, "xmms", "player_y", got[REG_MAIN].y);
		want[REG_MAIN] = got[REG_MAIN];
		child = reg_spawn(home, NULL);
		reg_find_windows(display, wins);
		reg_wait_boxes(display, wins, want);
		reg_quit(child);
		XCloseDisplay(display);
		test_remove_tree(home);
		g_free(home);
	}
}

static void test_malformed_dimensions_recover_safely(void)
{
	gint scale;

	for (scale = 1; scale <= ui_case_scale_limit(); scale++)
	{
		gchar *home = g_dir_make_tmp("xmms-startup-baddim-XXXXXX", NULL);
		gchar *player = slot("player", "40", "40");
		gchar *eq = slot("equalizer", "900", "40");
		gchar *pl = playlist_slot("40", "450", "0", "200");
		gchar *cover = cover_slot("1300", "450", "260", "230");
		gchar *cfg = config_text(scale, player, eq, pl, cover);
		Display *display = reg_open_display(NULL);
		Window wins[REG_COUNT];
		RegBox want[REG_COUNT], got[REG_COUNT], valid[3];
		GPid child;

		g_free(player);
		g_free(eq);
		g_free(pl);
		g_free(cover);
		reg_write_config(home, cfg);
		g_free(cfg);
		expected_custom(scale, want);
		valid[0] = want[REG_MAIN];
		valid[1] = want[REG_EQ];
		valid[2] = want[REG_CVR];
		child = reg_spawn(home, NULL);
		reg_find_windows(display, wins);
		reg_wait_stable(display, wins, got);
		g_assert_true(reg_same_box(&got[REG_MAIN], &want[REG_MAIN]));
		g_assert_true(reg_same_box(&got[REG_EQ], &want[REG_EQ]));
		g_assert_true(reg_same_box(&got[REG_CVR], &want[REG_CVR]));
		g_assert_cmpint(got[REG_PL].width, ==, 300 * scale);
		g_assert_cmpint(got[REG_PL].height, ==, 232 * scale);
		g_assert_cmpint(got[REG_PL].x, >=, 0);
		g_assert_cmpint(got[REG_PL].y, >=, 0);
		g_assert_cmpint(got[REG_PL].x + got[REG_PL].width, <=, SCREEN_W);
		g_assert_cmpint(got[REG_PL].y + got[REG_PL].height, <=,
				SCREEN_H);
		g_assert_false(reg_rects_overlap(&got[REG_PL], &valid[0]));
		g_assert_false(reg_rects_overlap(&got[REG_PL], &valid[1]));
		g_assert_false(reg_rects_overlap(&got[REG_PL], &valid[2]));
		reg_quit(child);
		reg_assert_int(home, "xmms", "playlist_width", 300);
		reg_assert_int(home, "xmms", "playlist_height", 232);
		want[REG_PL] = got[REG_PL];
		child = reg_spawn(home, NULL);
		reg_find_windows(display, wins);
		reg_wait_boxes(display, wins, want);
		reg_quit(child);
		XCloseDisplay(display);
		test_remove_tree(home);
		g_free(home);
	}
}

static void test_legacy_unset_migrates_cleanly(void)
{
	gint scale;

	for (scale = 1; scale <= ui_case_scale_limit(); scale++)
	{
		gchar *home = g_dir_make_tmp("xmms-startup-unset-XXXXXX", NULL);
		gchar *player = slot("player", "-1", "-1");
		gchar *eq = slot("equalizer", "900", "40");
		gchar *pl = playlist_slot("40", "450", "400", "200");
		gchar *cover = cover_slot("1300", "450", "260", "230");
		gchar *cfg = config_text(scale, player, eq, pl, cover);
		Display *display = reg_open_display(NULL);
		Window wins[REG_COUNT];
		RegBox want[REG_COUNT], got[REG_COUNT], valid[3];
		GPid child;

		g_free(player);
		g_free(eq);
		g_free(pl);
		g_free(cover);
		reg_write_config(home, cfg);
		g_free(cfg);
		expected_custom(scale, want);
		valid[0] = want[REG_EQ];
		valid[1] = want[REG_PL];
		valid[2] = want[REG_CVR];
		child = reg_spawn(home, NULL);
		reg_find_windows(display, wins);
		reg_wait_stable(display, wins, got);
		g_assert_true(reg_same_box(&got[REG_EQ], &want[REG_EQ]));
		g_assert_true(reg_same_box(&got[REG_PL], &want[REG_PL]));
		g_assert_true(reg_same_box(&got[REG_CVR], &want[REG_CVR]));
		assert_safe_placement(&got[REG_MAIN], valid, scale);
		reg_quit(child);
		reg_assert_int(home, "xmms", "player_x", got[REG_MAIN].x);
		reg_assert_int(home, "xmms", "player_y", got[REG_MAIN].y);
		want[REG_MAIN] = got[REG_MAIN];
		child = reg_spawn(home, NULL);
		reg_find_windows(display, wins);
		reg_wait_boxes(display, wins, want);
		reg_quit(child);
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
	g_test_message("ui-case-set=%s scale-limit=%d", ui_case_set_name(),
		       ui_case_scale_limit());
	g_test_add_func("/window-startup/existing-session-preserves-coordinates",
			test_existing_session_preserves_coordinates);
	if (!ui_case_set_representative())
	{
		g_test_add_func("/window-startup/negative-coordinates-preserved",
				test_negative_coordinates_preserved);
	}
	g_test_add_func("/window-startup/malformed-coordinates-recover-safely",
			test_malformed_coordinates_recover_safely);
	if (!ui_case_set_representative())
	{
		g_test_add_func("/window-startup/malformed-dimensions-recover-safely",
				test_malformed_dimensions_recover_safely);
	}
	g_test_add_func("/window-startup/legacy-unset-migrates-cleanly",
			test_legacy_unset_migrates_cleanly);
	return g_test_run();
}
