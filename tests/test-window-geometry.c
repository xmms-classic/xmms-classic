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
#include <string.h>
#include "xmms/main.h"
#include "window_geometry.h"
#include "instance_identity.h"

static void test_geometry_validation_states(void)
{
	ConfigFile *file = xmms_cfg_new();
	WindowGeometry g;

	window_geometry_parse(file, "xmms", "player_x", "player_y",
			      NULL, NULL, 0, 0, 0, 0, &g);
	g_assert_cmpint(g.state, ==, WINDOW_GEOMETRY_MISSING);

	xmms_cfg_write_int(file, "xmms", "player_x", 0);
	xmms_cfg_write_int(file, "xmms", "player_y", 0);
	window_geometry_parse(file, "xmms", "player_x", "player_y",
			      NULL, NULL, 0, 0, 0, 0, &g);
	g_assert_cmpint(g.state, ==, WINDOW_GEOMETRY_VALID);
	g_assert_cmpint(g.x, ==, 0);
	g_assert_cmpint(g.y, ==, 0);

	xmms_cfg_write_int(file, "xmms", "player_x", -420);
	xmms_cfg_write_int(file, "xmms", "player_y", 37);
	window_geometry_parse(file, "xmms", "player_x", "player_y",
			      NULL, NULL, 0, 0, 0, 0, &g);
	g_assert_cmpint(g.state, ==, WINDOW_GEOMETRY_VALID);
	g_assert_cmpint(g.x, ==, -420);
	g_assert_cmpint(g.y, ==, 37);

	xmms_cfg_write_int(file, "xmms", "player_x", -1);
	xmms_cfg_write_int(file, "xmms", "player_y", -1);
	window_geometry_parse(file, "xmms", "player_x", "player_y",
			      NULL, NULL, 0, 0, 0, 0, &g);
	g_assert_cmpint(g.state, ==, WINDOW_GEOMETRY_MISSING);

	xmms_cfg_write_string(file, "xmms", "player_x", "oops");
	xmms_cfg_write_int(file, "xmms", "player_y", 10);
	window_geometry_parse(file, "xmms", "player_x", "player_y",
			      NULL, NULL, 0, 0, 0, 0, &g);
	g_assert_cmpint(g.state, ==, WINDOW_GEOMETRY_INVALID);

	xmms_cfg_write_int(file, "xmms", "player_x", 10);
	window_geometry_parse(file, "xmms", "player_x", "player_y",
			      "playlist_width", "playlist_height",
			      300, 232, 275, 116, &g);
	g_assert_cmpint(g.state, ==, WINDOW_GEOMETRY_VALID);
	g_assert_false(g.dims_present);
	g_assert_cmpint(g.width, ==, 300);
	g_assert_cmpint(g.height, ==, 232);

	xmms_cfg_write_int(file, "xmms", "playlist_width", 0);
	xmms_cfg_write_int(file, "xmms", "playlist_height", 400);
	window_geometry_parse(file, "xmms", "player_x", "player_y",
			      "playlist_width", "playlist_height",
			      300, 232, 275, 116, &g);
	g_assert_cmpint(g.state, ==, WINDOW_GEOMETRY_INVALID);
	g_assert_cmpint(g.width, ==, 300);
	g_assert_cmpint(g.height, ==, 232);

	xmms_cfg_write_int(file, "xmms", "playlist_width", 550);
	window_geometry_parse(file, "xmms", "player_x", "player_y",
			      "playlist_width", "playlist_height",
			      300, 232, 275, 116, &g);
	g_assert_cmpint(g.state, ==, WINDOW_GEOMETRY_VALID);
	g_assert_true(g.dims_present);
	g_assert_cmpint(g.width, ==, 550);
	g_assert_cmpint(g.height, ==, 400);
	g_assert_true(window_geometry_usable(&g));

	xmms_cfg_remove_key(file, "xmms", "player_y");
	window_geometry_parse(file, "xmms", "player_x", "player_y",
			      NULL, NULL, 0, 0, 0, 0, &g);
	g_assert_cmpint(g.state, ==, WINDOW_GEOMETRY_INVALID);
	xmms_cfg_write_string(file, "xmms", "player_x", "bad");
	xmms_cfg_write_int(file, "xmms", "player_y", 10);
	window_geometry_parse(file, "xmms", "player_x", "player_y",
			      "playlist_width", "playlist_height",
			      300, 232, 275, 116, &g);
	g_assert_cmpint(g.state, ==, WINDOW_GEOMETRY_INVALID);
	g_assert_cmpint(g.width, ==, 550);
	g_assert_cmpint(g.height, ==, 400);
	xmms_cfg_free(file);
}

static void test_geometry_write_preserves_when_saving_disabled(void)
{
	ConfigFile *file = xmms_cfg_new();
	Config config;
	gint value = 0;

	memset(&config, 0, sizeof (config));
	xmms_cfg_write_int(file, "xmms", "player_x", 111);
	xmms_cfg_write_int(file, "xmms", "player_y", 222);
	xmms_cfg_write_int(file, "xmms", "playlist_width", 333);
	config.save_window_position = FALSE;
	config.player_x = 900;
	config.player_y = 910;
	config.playlist_width = 550;
	config.saved_playlist_width = 333;
	config.saved_playlist_height = 232;
	config.saved_playlist_dims_present = TRUE;
	window_geometry_write_config(file, &config);
	g_assert_true(xmms_cfg_read_int(file, "xmms", "player_x", &value));
	g_assert_cmpint(value, ==, 111);
	g_assert_true(xmms_cfg_read_int(file, "xmms", "player_y", &value));
	g_assert_cmpint(value, ==, 222);
	g_assert_true(xmms_cfg_read_int(file, "xmms", "playlist_width", &value));
	g_assert_cmpint(value, ==, 333);

	config.save_window_position = TRUE;
	window_geometry_write_config(file, &config);
	g_assert_true(xmms_cfg_read_int(file, "xmms", "player_x", &value));
	g_assert_cmpint(value, ==, 900);
	g_assert_true(xmms_cfg_read_int(file, "xmms", "playlist_width", &value));
	g_assert_cmpint(value, ==, 550);
	xmms_cfg_free(file);
}

static void test_geometry_scale_groups_preserve_detached_and_anchor(void)
{
	WindowRect rects[3] = {
		{ 100, 80, 275, 116 },
		{ 380, 80, 275, 116 },
		{ 100, 200, 550, 232 },
	};
	gboolean present[3] = { TRUE, TRUE, TRUE };

	window_geometry_scale_groups(rects, present, 3, 2.0);
	g_assert_cmpint(rects[0].x, ==, 100);
	g_assert_cmpint(rects[0].y, ==, 80);
	g_assert_cmpint(rects[1].x, ==, 380);
	g_assert_cmpint(rects[1].y, ==, 80);
	g_assert_cmpint(rects[2].x, ==, 100);
	g_assert_cmpint(rects[2].y, ==, 200);

	rects[1] = (WindowRect) { 375, 80, 275, 116 };
	rects[2] = (WindowRect) { 100, 196, 550, 232 };
	window_geometry_scale_groups(rects, present, 3, 2.0);
	g_assert_cmpint(rects[0].x, ==, 100);
	g_assert_cmpint(rects[0].y, ==, 80);
	g_assert_cmpint(rects[1].x, ==, 650);
	g_assert_cmpint(rects[1].y, ==, 80);
	g_assert_cmpint(rects[2].x, ==, 100);
	g_assert_cmpint(rects[2].y, ==, 312);
}

static void test_geometry_scale_layout_exact_contacts(void)
{
	WindowRect rects[4] = {
		{ 40, 40, 275, 116 },
		{ 40, 156, 275, 116 },
		{ 40, 272, 300, 232 },
		{ 315, 40, 275, 232 },
	};
	gint w2[4] = { 550, 275, 600, 550 };
	gint h2[4] = { 232, 116, 464, 464 };
	gboolean present[4] = { TRUE, TRUE, TRUE, TRUE };
	gint i;

	window_geometry_scale_layout(rects, w2, h2, present, 4, 2.0);
	g_assert_cmpint(rects[0].x, ==, 40);
	g_assert_cmpint(rects[0].y, ==, 40);
	g_assert_cmpint(rects[1].x, ==, 40);
	g_assert_cmpint(rects[1].y, ==, 272);
	g_assert_cmpint(rects[1].height, ==, 116);
	g_assert_cmpint(rects[2].x, ==, 40);
	g_assert_cmpint(rects[2].y, ==, 504);
	g_assert_cmpint(rects[3].x, ==, 590);
	g_assert_cmpint(rects[3].y, ==, 40);
	g_assert_cmpint(rects[3].width, ==, 550);
	g_assert_cmpint(rects[3].height, ==, 464);

	for (i = 0; i < 100; i++)
	{
		gint w1[4] = { 275, 275, 300, 275 };
		gint h1[4] = { 116, 116, 232, 232 };

		if (i % 2 == 0)
			window_geometry_scale_layout(rects, w1, h1, present, 4,
						     0.5);
		else
			window_geometry_scale_layout(rects, w2, h2, present, 4,
						     2.0);
	}
	g_assert_cmpint(rects[0].x, ==, 40);
	g_assert_cmpint(rects[0].y, ==, 40);
	g_assert_cmpint(rects[1].x, ==, 40);
	g_assert_cmpint(rects[1].y, ==, 272);
	g_assert_cmpint(rects[2].x, ==, 40);
	g_assert_cmpint(rects[2].y, ==, 504);
	g_assert_cmpint(rects[3].x, ==, 590);
	g_assert_cmpint(rects[3].y, ==, 40);

	rects[0] = (WindowRect) { 40, 40, 275, 116 };
	rects[1] = (WindowRect) { 40, 156, 275, 116 };
	rects[2] = (WindowRect) { 40, 272, 275, 232 };
	rects[3] = (WindowRect) { 320, 40, 275, 232 };
	{
		gint w_det[4] = { 550, 275, 550, 550 };
		gint h_det[4] = { 232, 116, 464, 464 };

		window_geometry_scale_layout(rects, w_det, h_det,
					     present, 4, 2.0);
	}
	g_assert_cmpint(rects[3].x, ==, 320);
	g_assert_cmpint(rects[3].y, ==, 40);
	g_assert_cmpint(rects[3].width, ==, 550);
	g_assert_cmpint(rects[3].height, ==, 464);
}

static void test_geometry_safe_placement_avoids_valid_windows(void)
{
	WindowRect workarea = { 0, 0, 1280, 1024 };
	WindowRect obstacles[2] = {
		{ 20, 20, 275, 116 },
		{ 20, 136, 275, 116 },
	};
	WindowRect eq = { 20, 200, 275, 116 };
	WindowRect placed;

	placed = window_geometry_safe_placement(&eq, 1, 275, 116,
						&workarea,
						WINDOW_ROLE_PLAYER);
	g_assert_cmpint(placed.x, ==, 20);
	g_assert_cmpint(placed.y, ==, 84);
	placed = window_geometry_safe_placement(obstacles, 2, 550, 232,
						&workarea,
						WINDOW_ROLE_PLAYLIST);
	g_assert_cmpint(placed.x, ==, 20);
	g_assert_cmpint(placed.y, ==, 252);
}

static void test_positions_roundtrip_recovery_and_monitor(void)
{
	ConfigFile *file = xmms_cfg_new();
	Config write_cfg, read_cfg;
	gint value = 0;

	memset(&write_cfg, 0, sizeof (write_cfg));
	write_cfg.save_window_position = TRUE;
	write_cfg.player_x = 50;
	write_cfg.player_y = 60;
	write_cfg.position_meta[WINDOW_RECOVERY_ROLE_PLAYER] =
		(WindowPositionMeta) {
		.recovery_present = TRUE,
		.recovery_x = 900, .recovery_y = 700,
		.monitor = g_strdup("DP-1"),
		.relative = TRUE, .rel_x = 10, .rel_y = 20,
		.hint_x = 50, .hint_y = 60, .hint_valid = TRUE,
		.recovery_monitor = g_strdup("HDMI-1"),
		.recovery_relative = TRUE,
		.recovery_rel_x = 30, .recovery_rel_y = 40,
		.recovery_hint_x = 900, .recovery_hint_y = 700,
		.recovery_hint_valid = TRUE
	};
	window_positions_write_config(file, &write_cfg);
	g_assert_true(xmms_cfg_read_int(file, "xmms", "player_recovery_x",
					&value));
	g_assert_cmpint(value, ==, 900);
	g_assert_true(xmms_cfg_read_int(file, "xmms", "player_recovery_y",
					&value));
	g_assert_cmpint(value, ==, 700);
	g_assert_true(xmms_cfg_read_int(file, "xmms", "player_rel_x", &value));
	g_assert_cmpint(value, ==, 10);
	memset(&read_cfg, 0, sizeof (read_cfg));
	read_cfg.player_x = 11;
	read_cfg.player_y = 22;
	window_positions_read_config(file, &read_cfg);
	g_assert_true(read_cfg.position_meta[0].recovery_present);
	g_assert_cmpint(read_cfg.position_meta[0].recovery_x, ==, 900);
	g_assert_cmpint(read_cfg.position_meta[0].recovery_y, ==, 700);
	g_assert_cmpstr(read_cfg.position_meta[0].monitor, ==, "DP-1");
	g_assert_true(read_cfg.position_meta[0].relative);
	g_assert_cmpint(read_cfg.position_meta[0].rel_y, ==, 20);
	g_assert_cmpstr(read_cfg.position_meta[0].recovery_monitor, ==,
			"HDMI-1");
	g_assert_cmpint(read_cfg.position_meta[0].recovery_rel_x, ==, 30);
	g_assert_cmpint(read_cfg.player_display_x, ==, 11);
	g_assert_cmpint(read_cfg.player_display_y, ==, 22);
	window_positions_meta_clear(&write_cfg.position_meta[0]);
	xmms_cfg_free(file);
}

static void test_positions_write_preserves_when_saving_disabled(void)
{
	ConfigFile *file = xmms_cfg_new();
	Config config;
	gint value = 0;

	memset(&config, 0, sizeof (config));
	xmms_cfg_write_int(file, "xmms", "player_recovery_x", 777);
	xmms_cfg_write_int(file, "xmms", "player_recovery_y", 888);
	config.save_window_position = FALSE;
	config.position_meta[0].recovery_present = TRUE;
	config.position_meta[0].recovery_x = 100;
	config.position_meta[0].recovery_y = 200;
	window_positions_write_config(file, &config);
	g_assert_true(xmms_cfg_read_int(file, "xmms", "player_recovery_x",
					&value));
	g_assert_cmpint(value, ==, 777);
	g_assert_true(xmms_cfg_read_int(file, "xmms", "player_recovery_y",
					&value));
	g_assert_cmpint(value, ==, 888);
	xmms_cfg_free(file);
}

static void test_instance_sections_isolated(void)
{
	ConfigFile *file = xmms_cfg_new();
	Config primary, secondary, read;
	gint value = 0;

	memset(&primary, 0, sizeof (primary));
	primary.save_window_position = TRUE;
	primary.player_x = 10;
	primary.player_y = 20;
	primary.playlist_x = 30;
	primary.playlist_y = 40;
	primary.playlist_width = 400;
	primary.playlist_height = 240;
	primary.equalizer_x = 50;
	primary.equalizer_y = 60;
	instance_identity_set_session(0);
	window_geometry_write_config(file, &primary);
	window_positions_write_config(file, &primary);
	xmms_cfg_write_int(file, "coverviewerxp", "window_x", 70);
	xmms_cfg_write_int(file, "coverviewerxp", "window_y", 80);

	memset(&secondary, 0, sizeof (secondary));
	secondary.save_window_position = TRUE;
	secondary.player_x = 510;
	secondary.player_y = 520;
	secondary.playlist_x = 530;
	secondary.playlist_y = 540;
	secondary.playlist_width = 550;
	secondary.playlist_height = 300;
	secondary.equalizer_x = 560;
	secondary.equalizer_y = 570;
	instance_identity_set_session(1);
	g_assert_cmpstr(instance_identity_config_section(), ==,
			"xmms.session.1");
	g_assert_cmpstr(instance_identity_cover_section(), ==,
			"coverviewerxp.session.1");
	window_geometry_write_config(file, &secondary);
	window_positions_write_config(file, &secondary);
	xmms_cfg_write_int(file, "coverviewerxp.session.1", "window_x", 580);
	xmms_cfg_write_int(file, "coverviewerxp.session.1", "window_y", 590);

	g_assert_true(xmms_cfg_read_int(file, "xmms", "player_x", &value));
	g_assert_cmpint(value, ==, 10);
	g_assert_true(xmms_cfg_read_int(file, "xmms", "playlist_width",
					&value));
	g_assert_cmpint(value, ==, 400);
	g_assert_true(xmms_cfg_read_int(file, "coverviewerxp", "window_x",
					&value));
	g_assert_cmpint(value, ==, 70);
	g_assert_true(xmms_cfg_read_int(file, "xmms.session.1", "player_x",
					&value));
	g_assert_cmpint(value, ==, 510);
	g_assert_true(xmms_cfg_read_int(file, "xmms.session.1",
					"playlist_height", &value));
	g_assert_cmpint(value, ==, 300);
	g_assert_true(xmms_cfg_read_int(file, "coverviewerxp.session.1",
					"window_x", &value));
	g_assert_cmpint(value, ==, 580);

	memset(&read, 0, sizeof (read));
	window_geometry_read_config(file, &read);
	window_positions_read_config(file, &read);
	g_assert_cmpint(read.player_x, ==, 510);
	g_assert_cmpint(read.player_y, ==, 520);
	g_assert_cmpint(read.playlist_width, ==, 550);
	g_assert_cmpint(read.playlist_height, ==, 300);
	g_assert_cmpint(read.equalizer_x, ==, 560);
	g_assert_cmpint(read.cover_x, ==, 580);
	g_assert_cmpint(read.cover_y, ==, 590);

	instance_identity_set_session(0);
	memset(&read, 0, sizeof (read));
	window_geometry_read_config(file, &read);
	window_positions_read_config(file, &read);
	g_assert_cmpint(read.player_x, ==, 10);
	g_assert_cmpint(read.player_y, ==, 20);
	g_assert_cmpint(read.playlist_width, ==, 400);
	g_assert_cmpint(read.equalizer_y, ==, 60);
	g_assert_cmpint(read.cover_x, ==, 70);
	g_assert_cmpint(read.cover_y, ==, 80);
	xmms_cfg_free(file);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/window-geometry/validation-states",
			test_geometry_validation_states);
	g_test_add_func("/window-geometry/write-preserves-disabled",
			test_geometry_write_preserves_when_saving_disabled);
	g_test_add_func("/window-geometry/scale-groups",
			test_geometry_scale_groups_preserve_detached_and_anchor);
	g_test_add_func("/window-geometry/scale-layout-exact-contacts",
			test_geometry_scale_layout_exact_contacts);
	g_test_add_func("/window-geometry/safe-placement",
			test_geometry_safe_placement_avoids_valid_windows);
	g_test_add_func("/window-geometry/positions-roundtrip-recovery",
			test_positions_roundtrip_recovery_and_monitor);
	g_test_add_func("/window-geometry/positions-disabled-preserves",
			test_positions_write_preserves_when_saving_disabled);
	g_test_add_func("/window-geometry/instance-sections-isolated",
			test_instance_sections_isolated);
	return g_test_run();
}
