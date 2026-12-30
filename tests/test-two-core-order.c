/*
 * Two-player shared configuration edit ordering tests.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <fcntl.h>
#include <signal.h>
#include <sys/file.h>
#include <unistd.h>

#include <glib.h>
#include <glib/gstdio.h>

#include "libxmms/ctrlproto.h"
#include "test-two-core-launch-support.h"

static const gchar two_core_order_config[] =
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
	"coverviewerxp_default_applied=TRUE\n";

static void set_and_wait(gint from, gint to, const gchar *key,
			 const gchar *value)
{
	two_core_config_set(from, "xmms", key, value);
	two_core_wait_config(to, key, value);
}

static void assert_shared_state(const gchar *settings, gint snap_value)
{
	two_core_assert_config_int(settings, "xmms", "snap_distance",
				   snap_value);
	two_core_assert_config_int(settings, "xmms", "player_x", 40);
	two_core_assert_config_int(settings, "xmms.session.1", "player_x", 650);
	two_core_wait_file_contains(settings, "config", "dim_titlebar=TRUE");
}

void run_two_core_order_test(TwoCoreHarness *harness);
void run_two_core_order_test(TwoCoreHarness *harness)
{
	gchar *settings = two_core_new_settings(harness);
	GPid primary;
	GPid secondary;
	gchar *value;
	gint signaled;

	two_core_write_config(settings, two_core_order_config);
	primary = two_core_spawn(harness, settings);
	two_core_wait_session(0, TRUE);
	secondary = two_core_spawn(harness, settings);
	two_core_wait_session(1, TRUE);
	set_and_wait(0, 1, "snap_distance", "20");
	set_and_wait(1, 0, "dim_titlebar", "TRUE");
	two_core_config_set(0, "xmms", "snap_distance", "25");
	signaled = kill(primary, SIGSTOP);
	g_assert_cmpint(signaled, ==, 0);
	two_core_config_set(1, "xmms", "snap_distance", "30");
	two_core_wait_file_contains(settings, "config", "snap_distance=30");
	signaled = kill(primary, SIGCONT);
	g_assert_cmpint(signaled, ==, 0);
	two_core_wait_config(0, "snap_distance", "30");
	two_core_wait_file_contains(settings, "config", "snap_distance=30");
	two_core_quit_player(0, primary);
	two_core_quit_player(1, secondary);
	two_core_wait_session(0, FALSE);
	two_core_wait_session(1, FALSE);
	assert_shared_state(settings, 30);
	primary = two_core_spawn(harness, settings);
	two_core_wait_session(0, TRUE);
	secondary = two_core_spawn(harness, settings);
	two_core_wait_session(1, TRUE);
	value = two_core_config_get(0, "xmms", "snap_distance");
	g_assert_cmpstr(value, ==, "30");
	g_free(value);
	set_and_wait(0, 1, "snap_distance", "40");
	set_and_wait(1, 0, "snap_distance", "50");
	two_core_wait_file_contains(settings, "config", "snap_distance=50");
	two_core_quit_player(1, secondary);
	two_core_quit_player(0, primary);
	two_core_wait_session(0, FALSE);
	two_core_wait_session(1, FALSE);
	assert_shared_state(settings, 50);
	primary = two_core_spawn(harness, settings);
	two_core_wait_session(0, TRUE);
	value = two_core_config_get(0, "xmms", "snap_distance");
	g_assert_cmpstr(value, ==, "50");
	g_free(value);
	two_core_quit_player(0, primary);
	two_core_wait_session(0, FALSE);
	test_remove_tree(settings);
	g_free(settings);
}

void run_two_core_prefs_apply_test(TwoCoreHarness *harness);
void run_two_core_prefs_apply_test(TwoCoreHarness *harness)
{
	gchar *settings = two_core_new_settings(harness);
	GPid primary;
	GPid secondary;
	gchar *value;
	gchar *current = NULL;
	guint32 status;
	gint signaled;

	two_core_write_config(settings, two_core_order_config);
	primary = two_core_spawn(harness, settings);
	two_core_wait_session(0, TRUE);
	secondary = two_core_spawn(harness, settings);
	two_core_wait_session(1, TRUE);
	status = two_core_config_apply(1, "xmms", "snap_distance", "10",
				       "30", &current);
	g_assert_cmpuint(status, ==, XMMS_CTRL_CONFIG_APPLY_OK);
	g_assert_cmpstr(current, ==, "30");
	g_clear_pointer(&current, g_free);
	two_core_wait_config(0, "snap_distance", "30");
	status = two_core_config_apply(0, "xmms", "snap_distance", "10",
				       "10", &current);
	g_assert_cmpuint(status, ==, XMMS_CTRL_CONFIG_APPLY_CONFLICT);
	g_assert_cmpstr(current, ==, "30");
	g_clear_pointer(&current, g_free);
	status = two_core_config_apply(0, "xmms", "dim_titlebar", "FALSE",
				       "TRUE", &current);
	g_assert_cmpuint(status, ==, XMMS_CTRL_CONFIG_APPLY_OK);
	g_assert_cmpstr(current, ==, "TRUE");
	g_clear_pointer(&current, g_free);
	two_core_wait_config(1, "dim_titlebar", "TRUE");
	status = two_core_config_apply(0, "xmms", "snap_distance", "30",
				       "40", &current);
	g_assert_cmpuint(status, ==, XMMS_CTRL_CONFIG_APPLY_OK);
	g_assert_cmpstr(current, ==, "40");
	g_clear_pointer(&current, g_free);
	signaled = kill(primary, SIGSTOP);
	g_assert_cmpint(signaled, ==, 0);
	status = two_core_config_apply(1, "xmms", "snap_distance", "30",
				       "50", &current);
	g_assert_cmpuint(status, ==, XMMS_CTRL_CONFIG_APPLY_OK);
	g_assert_cmpstr(current, ==, "50");
	g_clear_pointer(&current, g_free);
	two_core_wait_file_contains(settings, "config", "snap_distance=50");
	signaled = kill(primary, SIGCONT);
	g_assert_cmpint(signaled, ==, 0);
	two_core_wait_config(0, "snap_distance", "50");
	two_core_wait_file_contains(settings, "config", "snap_distance=50");
	two_core_quit_player(0, primary);
	two_core_quit_player(1, secondary);
	two_core_wait_session(0, FALSE);
	two_core_wait_session(1, FALSE);
	assert_shared_state(settings, 50);
	two_core_wait_file_contains(settings, "config", "playlist_font=test-font");
	primary = two_core_spawn(harness, settings);
	two_core_wait_session(0, TRUE);
	secondary = two_core_spawn(harness, settings);
	two_core_wait_session(1, TRUE);
	value = two_core_config_get(0, "xmms", "snap_distance");
	g_assert_cmpstr(value, ==, "50");
	g_free(value);
	value = two_core_config_get(1, "xmms", "dim_titlebar");
	g_assert_cmpstr(value, ==, "TRUE");
	g_free(value);
	value = two_core_config_get(1, "xmms", "playlist_font");
	g_assert_cmpstr(value, ==, "test-font");
	g_free(value);
	two_core_quit_player(0, primary);
	two_core_quit_player(1, secondary);
	two_core_wait_session(0, FALSE);
	two_core_wait_session(1, FALSE);
	test_remove_tree(settings);
	g_free(settings);
}
