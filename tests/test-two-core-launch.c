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
#include "../libxmms/xmmsctrl.h"
#include "../libxmms/configfile.h"
#include "../libxmms/ctrlproto.h"

static TwoCoreHarness harness;

static void wait_playing(gint session)
{
	gboolean playing = FALSE;

	for (guint attempt = 0; attempt < 500; attempt++)
	{
		if (xmms_remote_is_playing(session))
		{
			playing = TRUE;
			break;
		}
		g_usleep(20000);
	}
	g_assert_true(playing);
}

static void wait_config_float(const gchar *settings, const gchar *key,
			      gfloat expected)
{
	gchar *path = g_build_filename(settings, "config", NULL);
	gfloat value = 0.0f;

	for (guint attempt = 0; attempt < 500; attempt++)
	{
		ConfigFile *file = xmms_cfg_open_file(path);

		if (file)
		{
			gfloat got = 0.0f;

			if (xmms_cfg_read_float(file, "xmms", (gchar *) key,
						&got) &&
			    got > expected - 0.001f &&
			    got < expected + 0.001f)
			{
				xmms_cfg_free(file);
				value = got;
				break;
			}
			xmms_cfg_free(file);
		}
		g_usleep(20000);
	}
	g_assert_cmpfloat(value, >, expected - 0.001f);
	g_assert_cmpfloat(value, <, expected + 0.001f);
	g_free(path);
}

static void wait_remote_eq_legacy(gint session, gfloat expected)
{
	for (guint attempt = 0; attempt < 500; attempt++)
	{
		gfloat value = xmms_remote_get_eq_preamp(session);

		if (value > expected - 0.01f && value < expected + 0.01f)
			return;
		g_usleep(20000);
	}
	g_assert_cmpfloat(xmms_remote_get_eq_preamp(session), >,
			  expected - 0.01f);
}

static gchar *read_profile_file(const gchar *settings, const gchar *name)
{
	gchar *path = g_build_filename(settings, name, NULL);
	gchar *text = NULL;

	{
		gboolean ok = g_file_get_contents(path, &text, NULL, NULL);

		g_assert_true(ok);
	}
	g_free(path);
	return text;
}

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

static void test_shared_settings_sync_and_collision(void)
{
	gchar *settings = two_core_new_settings(&harness);
	gchar *track = two_core_write_long_wav(&harness, "sync-track.wav");
	const gchar *tracks[] = { track };
	GPid primary, secondary;
	gchar *current = NULL;
	guint32 status;

	two_core_write_config(settings,
		"[xmms]\n"
		"allow_multiple_instances=TRUE\n"
		"save_window_positions=TRUE\n"
		"snap_windows=FALSE\n"
		"skin_autoscale=FALSE\n"
		"player_visible=TRUE\n"
		"playlist_visible=FALSE\n"
		"equalizer_visible=FALSE\n"
		"player_x=40\nplayer_y=50\nplaylist_x=40\nplaylist_y=180\n"
		"equalizer_x=330\nequalizer_y=50\n"
		"dim_titlebar=FALSE\n"
		"snap_distance=10\n"
		"playlist_font=test-font\n"
		"repeat=TRUE\n"
		"[xmms.session.1]\n"
		"player_x=650\nplayer_y=420\nplaylist_x=650\nplaylist_y=550\n"
		"equalizer_x=950\nequalizer_y=420\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n");
	two_core_write_playlist(settings, "xmms.m3u", track);
	two_core_write_playlist(settings, "xmms.1.m3u", track);
	{
		gchar *sync = g_build_filename(settings, "config.sync", NULL);
		gboolean written = g_file_set_contents(
			sync, "[xmms]\nsnap_distance=99\ndim_titlebar=TRUE\n",
			-1, NULL);

		g_assert_true(written);
		g_free(sync);
	}
	primary = two_core_spawn(&harness, settings);
	two_core_wait_session(0, TRUE);
	secondary = two_core_spawn(&harness, settings);
	two_core_wait_session(1, TRUE);
	two_core_wait_playlist(0, tracks, 1);
	{
		gchar *initial = two_core_config_get(0, "xmms", "snap_distance");
		gchar *dim = two_core_config_get(0, "xmms", "dim_titlebar");

		g_assert_cmpstr(initial, ==, "10");
		g_assert_cmpstr(dim, ==, "FALSE");
		g_free(initial);
		g_free(dim);
	}
	xmms_remote_play(0);
	wait_playing(0);

	two_core_config_set(0, "xmms", "snap_distance", "30");
	two_core_wait_config(1, "snap_distance", "30");
	two_core_config_set(1, "xmms", "dim_titlebar", "TRUE");
	two_core_wait_config(0, "dim_titlebar", "TRUE");
	wait_playing(0);

	two_core_config_set(0, "xmms", "snap_distance", "35");
	two_core_wait_config(1, "snap_distance", "35");
	status = two_core_config_apply(1, "xmms", "snap_distance", "30", "40",
				       &current);
	g_assert_cmpuint(status, ==, XMMS_CTRL_CONFIG_APPLY_CONFLICT);
	g_assert_cmpstr(current, ==, "35");
	g_free(current);
	{
		gchar *value = two_core_config_get(1, "xmms", "snap_distance");

		g_assert_cmpstr(value, ==, "35");
		g_free(value);
	}
	wait_playing(0);

	two_core_quit_player(0, primary);
	two_core_quit_player(1, secondary);
	two_core_wait_session(0, FALSE);
	two_core_wait_session(1, FALSE);
	two_core_wait_file_contains(settings, "config", "snap_distance=35");
	two_core_wait_file_contains(settings, "config", "dim_titlebar=TRUE");
	two_core_assert_config_int(settings, "xmms", "player_x", 40);
	two_core_assert_config_int(settings, "xmms.session.1", "player_x", 650);

	test_remove_tree(settings);
	g_free(settings);
	g_free(track);
}

static void test_first_run_eq_migration_shared_profile(void)
{
	gchar *settings = two_core_new_settings(&harness);
	const gchar *initial =
		"[xmms]\n"
		"allow_multiple_instances=TRUE\n"
		"save_window_positions=FALSE\n"
		"player_visible=TRUE\n"
		"playlist_visible=FALSE\n"
		"equalizer_visible=FALSE\n"
		"skin_autoscale=FALSE\n"
		"get_info_on_demand=FALSE\n"
		"no_playlist_advance=TRUE\n"
		"equalizer_preamp=10\n"
		"equalizer_band0=-10\n"
		"snap_distance=10\n"
		"dim_titlebar=FALSE\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n";
	GPid primary, secondary;
	gchar *backup;
	gfloat expected;
	gfloat latest;
	ConfigFile *file;

	two_core_write_config(settings, initial);
	primary = two_core_spawn(&harness, settings);
	two_core_wait_session(0, TRUE);
	secondary = two_core_spawn(&harness, settings);
	two_core_wait_session(1, TRUE);
	two_core_config_set(0, "xmms", "snap_distance", "25");
	two_core_wait_config(1, "snap_distance", "25");
	two_core_config_set(1, "xmms", "dim_titlebar", "TRUE");
	two_core_wait_config(0, "dim_titlebar", "TRUE");
	two_core_wait_file_contains(settings, "config",
				    "equalizer_gain_format=db-v1");
	backup = read_profile_file(settings, "config.pre-db-v1.bak");
	g_assert_cmpstr(backup, ==, initial);
	g_free(backup);

	wait_config_float(settings, "equalizer_preamp",
			  10.0f * 0.6020599913279624f);
	expected = 3.010299956639812f;
	xmms_remote_set_eq_preamp(0, 5.0f);
	wait_remote_eq_legacy(0, 5.0f);
	two_core_config_set(0, "xmms", "snap_distance", "26");
	wait_config_float(settings, "equalizer_preamp", expected);
	xmms_remote_set_eq_preamp(1, 8.0f);
	wait_remote_eq_legacy(1, 8.0f);
	latest = 8.0f * 0.6020599913279624f;
	two_core_config_set(1, "xmms", "pause_between_songs_time", "3");
	two_core_wait_file_contains(settings, "config", "pause_between_songs_time=3");
	wait_config_float(settings, "equalizer_preamp", latest);
	xmms_remote_quit(1);
	two_core_wait_session(1, FALSE);
	{
		gchar *path = g_build_filename(settings, "config", NULL);
		gfloat value = 0.0f;

		file = xmms_cfg_open_file(path);
		g_assert_nonnull(file);
		g_assert_true(xmms_cfg_read_float(file, "xmms",
						  "equalizer_preamp",
						  &value));
		g_assert_cmpfloat_with_epsilon(value, latest, 1e-4f);
		xmms_cfg_free(file);
		g_free(path);
	}
	xmms_remote_quit(0);
	two_core_wait_session(0, FALSE);
	backup = read_profile_file(settings, "config.pre-db-v1.bak");
	g_assert_cmpstr(backup, ==, initial);
	g_free(backup);
	wait_config_float(settings, "equalizer_preamp", latest);
	two_core_wait_file_contains(settings, "config", "snap_distance=26");
	two_core_wait_file_contains(settings, "config", "dim_titlebar=TRUE");
	two_core_assert_config_int(settings, "xmms", "snap_distance", 26);

	test_remove_tree(settings);
	g_free(settings);
}

void run_two_core_order_test(TwoCoreHarness *harness);
void run_two_core_prefs_apply_test(TwoCoreHarness *harness);
void run_two_core_enlarge_test(TwoCoreHarness *harness);

static void test_ordered_shared_edits(void)
{
	run_two_core_order_test(&harness);
}

static void test_prefs_apply_reconcile(void)
{
	run_two_core_prefs_apply_test(&harness);
}

static void test_enlarge_shared_edits(void)
{
	run_two_core_enlarge_test(&harness);
}

int main(int argc, char **argv)
{
	gint result;

	two_core_init(&harness, argc, argv);
	g_test_add_func("/two-core-launch/save-restart-both-orders",
			test_save_and_restart_both_orders);
	g_test_add_func("/two-core-launch/separate-window-placement",
			test_separate_window_placement);
	g_test_add_func("/two-core-launch/shared-settings-sync",
			test_shared_settings_sync_and_collision);
	g_test_add_func("/two-core-launch/first-run-eq-migration",
			test_first_run_eq_migration_shared_profile);
	g_test_add_func("/two-core-launch/ordered-shared-edits",
			test_ordered_shared_edits);
	g_test_add_func("/two-core-launch/prefs-apply-reconcile",
			test_prefs_apply_reconcile);
	g_test_add_func("/two-core-launch/enlarge-shared-edits",
			test_enlarge_shared_edits);
	result = g_test_run();
	return two_core_cleanup(&harness, result);
}
