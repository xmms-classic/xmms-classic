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

#include "xmms/xmms.h"
#include "xmms/skin.h"
#include "xmms/main.h"
#include "xmms/main_internal.h"
#include "xmms/output.h"
#include "xmms/outputplugin.h"
#include "xmms/playlist.h"
#include "cvr_default.h"
#include "libxmms/configfile.h"
#include "libxmms/xmms_paths.h"

#include <glib/gstdio.h>
#include <string.h>

Config cfg;
void config_save_schedule_eq_migration(void)
{
}
void config_save_note_loaded(ConfigFile *cfgfile)
{
	(void) cfgfile;
}
void config_save_note_startup_error(const gchar *error)
{
	(void) error;
}
void skinnedwin_layout_sync(void)
{
}
GList *disabled_iplugins;
gboolean xmms_first_run = FALSE;
gboolean playlist_font_scale_from_config = FALSE;
gchar *plugin_dir_list[] = { NULL, NULL };
Skin *skin;

static gchar *mock_general_list;

gchar *output_plugin_resolve_default(const gchar *configured,
				     const gchar *output_plugin_dir)
{
	(void) output_plugin_dir;
	return configured ? g_strdup(configured) : NULL;
}

OutputPlugin *get_current_output_plugin(void)
{
	return NULL;
}

gchar *general_stringify_enabled_list(void)
{
	return mock_general_list ? g_strdup(mock_general_list) : NULL;
}

gchar *vis_stringify_enabled_list(void)
{
	return NULL;
}

gchar *effect_stringify_enabled_list(void)
{
	return NULL;
}

gint get_playlist_position(void)
{
	return 0;
}

gboolean playlist_save(char *filename, gboolean is_pls)
{
	(void) filename;
	(void) is_pls;
	return TRUE;
}

static CvrUpgradeGeometryInput base_input(void)
{
	CvrUpgradeGeometryInput in;

	memset(&in, 0, sizeof (in));
	in.workarea = (CvrUpgradeRect) { 0, 0, 1920, 1080 };
	in.main_rect = (CvrUpgradeRect) { 100, 100, 275, 116 };
	in.main_visible = TRUE;
	in.cvr_width = 275;
	in.cvr_height = 232;
	return in;
}

static gboolean rect_contains(const CvrUpgradeRect *outer,
			      const CvrUpgradeRect *inner)
{
	return inner->x >= outer->x && inner->y >= outer->y &&
	       (gint64) inner->x + inner->width <=
	       (gint64) outer->x + outer->width &&
	       (gint64) inner->y + inner->height <=
	       (gint64) outer->y + outer->height;
}

static void assert_rect_eq(const CvrUpgradeRect *rect, gint x, gint y,
			   gint w, gint h)
{
	g_assert_cmpint(rect->x, ==, x);
	g_assert_cmpint(rect->y, ==, y);
	g_assert_cmpint(rect->width, ==, w);
	g_assert_cmpint(rect->height, ==, h);
}

static void test_right_of_eq_when_eq_beside_main(void)
{
	CvrUpgradeGeometryInput in = base_input();
	CvrUpgradePlacement p;

	in.equalizer_visible = TRUE;
	in.equalizer_rect = (CvrUpgradeRect) { 375, 100, 275, 116 };
	in.playlist_visible = TRUE;
	in.playlist_rect = (CvrUpgradeRect) { 100, 216, 550, 232 };

	p = cvr_upgrade_choose_placement(&in);
	g_assert_true(p.place);
	g_assert_true(p.clean);
	g_assert_cmpint(p.candidate, ==, 1);
	assert_rect_eq(&p.rect, 650, 100, 275, 232);
}

static void test_right_of_main_when_eq_below_or_hidden(void)
{
	CvrUpgradeGeometryInput in = base_input();
	CvrUpgradePlacement p;

	in.equalizer_visible = TRUE;
	in.equalizer_rect = (CvrUpgradeRect) { 80, 216, 275, 116 };
	in.playlist_visible = TRUE;
	in.playlist_rect = (CvrUpgradeRect) { 100, 332, 550, 232 };

	p = cvr_upgrade_choose_placement(&in);
	g_assert_true(p.place && p.clean);
	g_assert_cmpint(p.candidate, ==, 1);
	assert_rect_eq(&p.rect, 375, 100, 275, 232);

	in.equalizer_visible = FALSE;
	in.equalizer_rect = (CvrUpgradeRect) { 375, 100, 275, 116 };
	in.playlist_rect = (CvrUpgradeRect) { 100, 332, 550, 232 };
	p = cvr_upgrade_choose_placement(&in);
	g_assert_true(p.place && p.clean);
	g_assert_cmpint(p.candidate, ==, 1);
	assert_rect_eq(&p.rect, 375, 100, 275, 232);
}

static void test_below_playlist_when_right_blocked_or_off_workarea(void)
{
	CvrUpgradeGeometryInput in = base_input();
	CvrUpgradePlacement p;

	in.playlist_visible = TRUE;
	in.playlist_rect = (CvrUpgradeRect) { 50, 116, 700, 232 };
	p = cvr_upgrade_choose_placement(&in);
	g_assert_true(p.place && p.clean);
	g_assert_cmpint(p.candidate, ==, 2);
	assert_rect_eq(&p.rect, 100, 348, 275, 232);

	in = base_input();
	in.workarea = (CvrUpgradeRect) { 0, 0, 900, 800 };
	in.equalizer_visible = TRUE;
	in.equalizer_rect = (CvrUpgradeRect) { 375, 100, 275, 116 };
	in.playlist_visible = TRUE;
	in.playlist_rect = (CvrUpgradeRect) { 100, 216, 500, 232 };
	p = cvr_upgrade_choose_placement(&in);
	g_assert_true(p.place && p.clean);
	g_assert_cmpint(p.candidate, ==, 2);
	assert_rect_eq(&p.rect, 100, 448, 275, 232);
}

static void test_below_main_eq_cluster_when_playlist_hidden(void)
{
	CvrUpgradeGeometryInput in = base_input();
	CvrUpgradePlacement p;

	in.workarea = (CvrUpgradeRect) { 0, 0, 600, 1000 };
	in.playlist_visible = FALSE;
	in.playlist_rect = (CvrUpgradeRect) { 100, 332, 275, 232 };
	in.equalizer_visible = TRUE;
	in.equalizer_rect = (CvrUpgradeRect) { 60, 216, 275, 116 };
	p = cvr_upgrade_choose_placement(&in);
	g_assert_true(p.place && p.clean);
	g_assert_cmpint(p.candidate, ==, 2);
	assert_rect_eq(&p.rect, 100, 332, 275, 232);

	in = base_input();
	in.workarea = (CvrUpgradeRect) { 0, 0, 600, 1000 };
	in.playlist_visible = FALSE;
	in.equalizer_visible = TRUE;
	in.equalizer_rect = (CvrUpgradeRect) { 375, 100, 275, 160 };
	p = cvr_upgrade_choose_placement(&in);
	g_assert_true(p.place && p.clean);
	g_assert_cmpint(p.candidate, ==, 2);
	assert_rect_eq(&p.rect, 100, 260, 275, 232);
}

static void test_left_of_main_when_right_and_below_blocked(void)
{
	CvrUpgradeGeometryInput in = base_input();
	CvrUpgradePlacement p;

	in.workarea = (CvrUpgradeRect) { 0, 0, 1500, 1000 };
	in.main_rect = (CvrUpgradeRect) { 400, 200, 275, 116 };
	in.playlist_visible = TRUE;
	in.playlist_rect = (CvrUpgradeRect) { 400, 180, 700, 100 };

	p = cvr_upgrade_choose_placement(&in);
	g_assert_true(p.place && p.clean);
	g_assert_cmpint(p.candidate, ==, 3);
	assert_rect_eq(&p.rect, 125, 200, 275, 232);
}

static void test_fallback_largest_area_clamped_inside_workarea(void)
{
	CvrUpgradeGeometryInput in = base_input();
	CvrUpgradePlacement p;

	in.workarea = (CvrUpgradeRect) { 0, 0, 500, 300 };
	in.main_rect = (CvrUpgradeRect) { 50, 40, 275, 116 };
	in.equalizer_visible = TRUE;
	in.equalizer_rect = (CvrUpgradeRect) { 50, 156, 275, 116 };
	in.playlist_visible = TRUE;
	in.playlist_rect = (CvrUpgradeRect) { 50, 50, 400, 200 };
	p = cvr_upgrade_choose_placement(&in);
	g_assert_true(p.place);
	g_assert_false(p.clean);
	g_assert_cmpint(p.candidate, ==, 1);
	assert_rect_eq(&p.rect, 225, 40, 275, 232);
	g_assert_true(rect_contains(&in.workarea, &p.rect));

	in = base_input();
	in.workarea = (CvrUpgradeRect) { 2000, -100, 500, 500 };
	in.main_rect = (CvrUpgradeRect) { 2200, 50, 275, 116 };
	in.playlist_visible = TRUE;
	in.playlist_rect = (CvrUpgradeRect) { 2150, -150, 200, 30 };
	p = cvr_upgrade_choose_placement(&in);
	g_assert_true(p.place);
	g_assert_false(p.clean);
	g_assert_cmpint(p.candidate, ==, 2);
	assert_rect_eq(&p.rect, 2200, -100, 275, 232);
	g_assert_true(rect_contains(&in.workarea, &p.rect));
}

static void test_non_primary_monitor_workarea_origin(void)
{
	CvrUpgradeGeometryInput in = base_input();
	CvrUpgradePlacement p;

	in.workarea = (CvrUpgradeRect) { 1920, 0, 1920, 1080 };
	in.main_rect = (CvrUpgradeRect) { 2000, 200, 275, 116 };
	in.equalizer_visible = TRUE;
	in.equalizer_rect = (CvrUpgradeRect) { 2275, 200, 275, 116 };
	in.playlist_visible = TRUE;
	in.playlist_rect = (CvrUpgradeRect) { 2000, 400, 550, 232 };
	p = cvr_upgrade_choose_placement(&in);
	g_assert_true(p.place && p.clean);
	g_assert_cmpint(p.candidate, ==, 1);
	assert_rect_eq(&p.rect, 2550, 200, 275, 232);

	in.workarea = (CvrUpgradeRect) { -1920, 0, 1920, 1080 };
	in.main_rect = (CvrUpgradeRect) { -1750, 200, 275, 116 };
	in.equalizer_visible = FALSE;
	p = cvr_upgrade_choose_placement(&in);
	g_assert_true(p.place && p.clean);
	assert_rect_eq(&p.rect, -1475, 200, 275, 232);
	g_assert_true(p.rect.x >= in.workarea.x);
}

static void test_monitor_workarea_uses_main_window_monitor(void)
{
	CvrUpgradeRect monitors[2] = {
		{ 0, 0, 1920, 1080 },
		{ 1920, 30, 2560, 1400 },
	};
	CvrUpgradeRect workareas[2] = {
		{ 0, 40, 1920, 1040 },
		{ 1920, 90, 2560, 1340 },
	};
	CvrUpgradeRect main_on_second = { 2300, 200, 275, 116 };
	CvrUpgradeRect main_on_first = { 100, 100, 275, 116 };
	CvrUpgradeRect straddling_left = { 1750, 200, 275, 116 };
	CvrUpgradeRect straddling_right = { 1850, 200, 275, 116 };
	CvrUpgradeRect wa;

	wa = cvr_upgrade_monitor_workarea(monitors, workareas, 2, &main_on_second);
	assert_rect_eq(&wa, 1920, 90, 2560, 1340);

	wa = cvr_upgrade_monitor_workarea(monitors, workareas, 2, &main_on_first);
	assert_rect_eq(&wa, 0, 40, 1920, 1040);

	wa = cvr_upgrade_monitor_workarea(monitors, NULL, 2, &main_on_second);
	assert_rect_eq(&wa, 1920, 30, 2560, 1400);

	wa = cvr_upgrade_monitor_workarea(monitors, workareas, 2, &straddling_left);
	assert_rect_eq(&wa, 0, 40, 1920, 1040);
	wa = cvr_upgrade_monitor_workarea(monitors, workareas, 2, &straddling_right);
	assert_rect_eq(&wa, 1920, 90, 2560, 1340);

	workareas[1].width = 0;
	wa = cvr_upgrade_monitor_workarea(monitors, workareas, 2, &main_on_second);
	assert_rect_eq(&wa, 1920, 30, 2560, 1400);
	workareas[1].width = 2560;

	{
		CvrUpgradeGeometryInput in = base_input();
		CvrUpgradePlacement p;

		in.workarea = cvr_upgrade_monitor_workarea(monitors, workareas, 2,
							  &main_on_second);
		in.main_rect = main_on_second;
		p = cvr_upgrade_choose_placement(&in);
		g_assert_true(p.place && p.clean);
		assert_rect_eq(&p.rect, 2300 + 275, 200, 275, 232);
		g_assert_cmpint(p.rect.y, >=, in.workarea.y);
	}
}

static void test_hidden_main_avoids_visible_windows(void)
{
	CvrUpgradeGeometryInput in = base_input();
	CvrUpgradePlacement p;

	in.main_visible = FALSE;
	in.equalizer_visible = TRUE;
	in.equalizer_rect = (CvrUpgradeRect) { 375, 100, 275, 116 };
	in.playlist_visible = TRUE;
	in.playlist_rect = (CvrUpgradeRect) { 100, 216, 550, 232 };
	p = cvr_upgrade_choose_placement(&in);
	g_assert_true(p.place && p.clean);
	g_assert_false(p.rect.x < in.equalizer_rect.x + in.equalizer_rect.width &&
		       in.equalizer_rect.x < p.rect.x + p.rect.width &&
		       p.rect.y < in.equalizer_rect.y + in.equalizer_rect.height &&
		       in.equalizer_rect.y < p.rect.y + p.rect.height);
	g_assert_false(p.rect.x < in.playlist_rect.x + in.playlist_rect.width &&
		       in.playlist_rect.x < p.rect.x + p.rect.width &&
		       p.rect.y < in.playlist_rect.y + in.playlist_rect.height &&
		       in.playlist_rect.y < p.rect.y + p.rect.height);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/cvr-upgrade/right-of-eq-when-eq-beside-main",
			test_right_of_eq_when_eq_beside_main);
	g_test_add_func("/cvr-upgrade/right-of-main-when-eq-below-or-hidden",
			test_right_of_main_when_eq_below_or_hidden);
	g_test_add_func("/cvr-upgrade/below-playlist-when-right-blocked",
			test_below_playlist_when_right_blocked_or_off_workarea);
	g_test_add_func("/cvr-upgrade/below-main-eq-when-playlist-hidden",
			test_below_main_eq_cluster_when_playlist_hidden);
	g_test_add_func("/cvr-upgrade/left-of-main-when-right-and-below-blocked",
			test_left_of_main_when_right_and_below_blocked);
	g_test_add_func("/cvr-upgrade/fallback-largest-area-clamped",
			test_fallback_largest_area_clamped_inside_workarea);
	g_test_add_func("/cvr-upgrade/non-primary-monitor-workarea-origin",
			test_non_primary_monitor_workarea_origin);
	g_test_add_func("/cvr-upgrade/monitor-workarea-from-main-monitor",
			test_monitor_workarea_uses_main_window_monitor);
	g_test_add_func("/cvr-upgrade/hidden-main-avoids-visible-windows",
			test_hidden_main_avoids_visible_windows);
	return g_test_run();
}
