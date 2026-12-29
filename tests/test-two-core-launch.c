/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 XMMS Classic contributors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <glib.h>
#include <string.h>
#include <X11/Xlib.h>

#include "test-two-core-launch-support.h"

static TwoCoreHarness harness;

static void test_save_and_restart_both_orders(void)
{
	gchar *settings = two_core_new_settings(&harness);
	gchar *p0 = two_core_write_wav(&harness, "primary-0.wav");
	gchar *p1 = two_core_write_wav(&harness, "primary-1.wav");
	gchar *p2 = two_core_write_wav(&harness, "primary-2.wav");
	gchar *s0 = two_core_write_wav(&harness, "secondary-0.wav");
	gchar *s1 = two_core_write_wav(&harness, "secondary-1.wav");
	gchar *s2 = two_core_write_wav(&harness, "secondary-2.wav");
	const gchar *primary_initial[] = { p0 };
	const gchar *secondary_initial[] = { s0 };
	const gchar *primary_list[] = { p1, p2 };
	const gchar *secondary_list[] = { s1 };
	const gchar *primary_later[] = { p2 };
	const gchar *secondary_later[] = { s2 };
	GPid primary, secondary;
	GPid first_spawn, second_spawn;

	two_core_write_config(settings,
		"[xmms]\n"
		"allow_multiple_instances=TRUE\n"
		"save_window_positions=FALSE\n"
		"player_visible=TRUE\n"
		"playlist_visible=FALSE\n"
		"equalizer_visible=FALSE\n"
		"skin_autoscale=FALSE\n"
		"get_info_on_demand=FALSE\n"
		"no_playlist_advance=TRUE\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n");
	two_core_write_playlist(settings, "xmms.m3u", p0);
	two_core_write_playlist(settings, "xmms.1.m3u", s0);

	primary = two_core_spawn(&harness, settings);
	two_core_wait_session(0, TRUE);
	secondary = two_core_spawn(&harness, settings);
	two_core_wait_session(1, TRUE);
	two_core_wait_playlist(0, primary_initial, 1);
	two_core_wait_playlist(1, secondary_initial, 1);

	two_core_set_playlist(0, primary_list, 2);
	two_core_set_playlist(1, secondary_list, 1);
	two_core_wait_playlist(0, primary_list, 2);
	two_core_wait_playlist(1, secondary_list, 1);

	two_core_quit_player(0, primary);
	two_core_wait_session(1, TRUE);
	two_core_wait_playlist(1, secondary_list, 1);
	two_core_wait_file_contains(settings, "xmms.m3u", p1);
	two_core_wait_file_contains(settings, "xmms.1.m3u", s1);

	primary = two_core_spawn(&harness, settings);
	two_core_wait_session(0, TRUE);
	two_core_wait_playlist(0, primary_list, 2);
	two_core_wait_playlist(1, secondary_list, 1);
	two_core_assert_playlist_files(settings, primary_list, 2, secondary_list, 1);

	two_core_quit_player(1, secondary);
	two_core_wait_session(0, TRUE);
	two_core_wait_playlist(0, primary_list, 2);
	two_core_wait_file_contains(settings, "xmms.1.m3u", s1);

	secondary = two_core_spawn(&harness, settings);
	two_core_wait_session(1, TRUE);
	two_core_wait_playlist(1, secondary_list, 1);
	two_core_wait_playlist(0, primary_list, 2);
	two_core_assert_playlist_files(settings, primary_list, 2, secondary_list, 1);

	two_core_set_playlist(0, primary_later, 1);
	two_core_set_playlist(1, secondary_later, 1);
	two_core_wait_playlist(0, primary_later, 1);
	two_core_wait_playlist(1, secondary_later, 1);

	two_core_quit_player(1, secondary);
	two_core_wait_session(0, TRUE);
	two_core_quit_player(0, primary);
	two_core_wait_session(0, FALSE);
	two_core_wait_session(1, FALSE);
	two_core_assert_playlist_files(settings, primary_later, 1,
			      secondary_later, 1);

	primary = two_core_spawn(&harness, settings);
	two_core_wait_session(0, TRUE);
	secondary = two_core_spawn(&harness, settings);
	two_core_wait_session(1, TRUE);
	two_core_wait_playlist(0, primary_later, 1);
	two_core_wait_playlist(1, secondary_later, 1);
	two_core_quit_player(0, primary);
	two_core_wait_session(1, TRUE);
	two_core_quit_player(1, secondary);
	two_core_wait_session(0, FALSE);
	two_core_wait_session(1, FALSE);
	two_core_assert_playlist_files(settings, primary_later, 1,
			      secondary_later, 1);

	first_spawn = two_core_spawn(&harness, settings);
	two_core_wait_session(0, TRUE);
	second_spawn = two_core_spawn(&harness, settings);
	two_core_wait_session(1, TRUE);
	two_core_wait_playlist(0, primary_later, 1);
	two_core_wait_playlist(1, secondary_later, 1);
	two_core_quit_player(1, second_spawn);
	two_core_wait_session(0, TRUE);
	two_core_quit_player(0, first_spawn);
	two_core_wait_session(0, FALSE);
	two_core_wait_session(1, FALSE);

	test_remove_tree(settings);
	g_free(settings);
	g_free(p0);
	g_free(p1);
	g_free(p2);
	g_free(s0);
	g_free(s1);
	g_free(s2);
}

static void test_separate_window_placement(void)
{
	gchar *settings = two_core_new_settings(&harness);
	GPid primary, secondary;
	const gint expected_x[2] = { 40, 650 };
	const gint expected_y[2] = { 50, 420 };

	two_core_write_config(settings,
		"[xmms]\n"
		"allow_multiple_instances=TRUE\n"
		"save_window_positions=TRUE\n"
		"snap_windows=FALSE\n"
		"skin_autoscale=FALSE\n"
		"player_visible=TRUE\n"
		"playlist_visible=FALSE\n"
		"equalizer_visible=FALSE\n"
		"player_x=40\n"
		"player_y=50\n"
		"playlist_x=40\n"
		"playlist_y=180\n"
		"equalizer_x=330\n"
		"equalizer_y=50\n"
		"[xmms.session.1]\n"
		"player_x=650\n"
		"player_y=420\n"
		"playlist_x=650\n"
		"playlist_y=550\n"
		"equalizer_x=950\n"
		"equalizer_y=420\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n");

	primary = two_core_spawn(&harness, settings);
	two_core_wait_session(0, TRUE);
	secondary = two_core_spawn(&harness, settings);
	two_core_wait_session(1, TRUE);
	g_assert_true(two_core_wait_windows(&harness, "XMMS", expected_x,
				       expected_y, 2));

	two_core_quit_player(0, primary);
	two_core_quit_player(1, secondary);
	two_core_wait_session(0, FALSE);
	two_core_wait_session(1, FALSE);
	two_core_assert_config_int(settings, "xmms", "player_x", 40);
	two_core_assert_config_int(settings, "xmms.session.1", "player_x", 650);

	test_remove_tree(settings);
	g_free(settings);
}

int main(int argc, char **argv)
{
	gint result;

	two_core_init(&harness, argc, argv);
	g_test_add_func("/two-core-launch/save-restart-both-orders",
			test_save_and_restart_both_orders);
	g_test_add_func("/two-core-launch/separate-window-placement",
			test_separate_window_placement);
	result = g_test_run();
	return two_core_cleanup(&harness, result);
}
