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
#include "window_recovery.h"

static WindowRecoveryWindow make_main(gint x, gint y, gint scale)
{
	WindowRecoveryWindow w;

	memset(&w, 0, sizeof (w));
	w.rect = (WindowRect) { x, y, 275 * scale, 116 * scale };
	w.titlebar_height = 14 * scale;
	w.drag_region = (WindowRect) {
		x + 15 * scale, y, 229 * scale, 14 * scale
	};
	w.scale = scale;
	w.role = WINDOW_RECOVERY_ROLE_PLAYER;
	w.present = TRUE;
	return w;
}

static WindowRecoveryWindow make_window(gint x, gint y, gint w, gint h,
					WindowRecoveryRole role)
{
	WindowRecoveryWindow win;

	memset(&win, 0, sizeof (win));
	win.rect = (WindowRect) { x, y, w, h };
	win.titlebar_height = 14;
	win.drag_region = (WindowRect) { x, y, w, 14 };
	win.scale = 1;
	win.role = role;
	win.present = TRUE;
	return win;
}

static void test_accessible_threshold_and_controls(void)
{
	WindowRect wa = { 0, 0, 1280, 1024 };
	WindowRecoveryWindow w = make_main(-230, 100, 1);
	WindowRecoveryWindow hidden = make_main(-1000, 100, 1);

	g_assert_false(window_recovery_window_accessible(&w, &wa, 1));
	w.rect.x = -212;
	w.drag_region.x = -212 + 15;
	g_assert_true(window_recovery_window_accessible(&w, &wa, 1));

	w = make_main(-244, 100, 1);
	g_assert_false(window_recovery_window_accessible(&w, &wa, 1));

	w = make_main(0, -10, 1);
	g_assert_false(window_recovery_window_accessible(&w, &wa, 1));
	w = make_main(0, -7, 1);
	g_assert_true(window_recovery_window_accessible(&w, &wa, 1));

	w = make_main(-425, 100, 2);
	g_assert_false(window_recovery_window_accessible(&w, &wa, 1));
	w.rect.x = -424;
	w.drag_region.x = -424 + 30;
	g_assert_true(window_recovery_window_accessible(&w, &wa, 1));

	hidden.present = FALSE;
	g_assert_false(window_recovery_window_accessible(&hidden, &wa, 1));
}

static void test_detached_minimal_move_preserves_accessible(void)
{
	WindowRect wa = { 0, 0, 1280, 1024 };
	WindowRecoveryWindow windows[2];
	WindowRecoveryResult results[2];
	WindowRecoveryInput in = { &wa, 1, windows, 2 };

	windows[0] = make_main(-230, 100, 1);
	windows[1] = make_main(500, 100, 1);
	window_recovery_plan(&in, results);
	g_assert_true(results[0].moved);
	g_assert_false(results[0].accessible_before);
	g_assert_cmpint(results[0].intended.x, ==, -230);
	g_assert_cmpint(results[0].rect.x, ==, -212);
	g_assert_cmpint(results[0].rect.y, ==, 100);
	g_assert_cmpint(results[0].rect.width, ==, 275);
	g_assert_cmpint(results[0].rect.height, ==, 116);
	g_assert_false(results[1].moved);
	g_assert_true(results[1].accessible_before);
	g_assert_cmpint(results[1].rect.x, ==, 500);
}

static void test_docked_group_translates_together(void)
{
	WindowRect wa = { 0, 0, 1280, 1024 };
	WindowRecoveryWindow windows[2];
	WindowRecoveryResult results[2];
	WindowRecoveryInput in = { &wa, 1, windows, 2 };

	windows[0] = make_window(100, -80, 275, 116,
				 WINDOW_RECOVERY_ROLE_PLAYER);
	windows[1] = make_window(100, 36, 275, 116,
				 WINDOW_RECOVERY_ROLE_EQUALIZER);
	window_recovery_plan(&in, results);
	g_assert_true(results[0].moved);
	g_assert_true(results[1].moved);
	g_assert_cmpint(results[0].rect.y, ==, -7);
	g_assert_cmpint(results[1].rect.y, ==, 109);
	g_assert_cmpint(results[1].rect.y - results[0].rect.y, ==, 116);
	g_assert_cmpint(results[0].rect.x, ==, 100);
	g_assert_cmpint(results[1].rect.x, ==, 100);
}

static void test_group_avoids_overlap_and_new_docking(void)
{
	WindowRect wa = { 0, 0, 1280, 1024 };
	WindowRecoveryWindow windows[2];
	WindowRecoveryResult results[2];
	WindowRecoveryInput in = { &wa, 1, windows, 2 };

	windows[0] = make_main(-230, 100, 1);
	windows[1] = make_window(-212, 100, 275, 116,
				 WINDOW_RECOVERY_ROLE_COVER);
	window_recovery_plan(&in, results);
	g_assert_true(results[0].moved);
	g_assert_false(results[1].moved);
	{
		WindowRect a = results[0].rect;
		WindowRect o = results[1].rect;

		g_assert_false(a.x < o.x + o.width &&
			       o.x < a.x + a.width &&
			       a.y < o.y + o.height &&
			       o.y < a.y + a.height);
		g_assert_false((a.x + a.width == o.x ||
				o.x + o.width == a.x) &&
			       a.y <= o.y + o.height &&
			       o.y <= a.y + a.height);
		g_assert_false((a.y + a.height == o.y ||
				o.y + o.height == a.y) &&
			       a.x <= o.x + o.width &&
			       o.x <= a.x + a.width);
	}
	g_assert_cmpint(results[0].rect.y, ==, 217);
}

static void test_oversized_group_prioritizes_player(void)
{
	WindowRect wa = { 0, 0, 400, 100 };
	WindowRecoveryWindow windows[2];
	WindowRecoveryResult results[2];
	WindowRecoveryInput in = { &wa, 1, windows, 2 };

	windows[0] = make_window(10, -110, 275, 116,
				 WINDOW_RECOVERY_ROLE_PLAYER);
	windows[1] = make_window(10, 6, 275, 116,
				 WINDOW_RECOVERY_ROLE_EQUALIZER);
	window_recovery_plan(&in, results);
	g_assert_true(results[0].moved);
	g_assert_true(results[1].moved);
	g_assert_cmpint(results[1].rect.y - results[0].rect.y, ==, 116);
	g_assert_cmpint(results[0].rect.x, ==, 10);
	g_assert_true(window_recovery_window_accessible(
		&(WindowRecoveryWindow) {
			.rect = results[0].rect,
			.drag_region = { 10, results[0].rect.y, 275, 14 },
			.titlebar_height = 14,
			.scale = 1,
			.present = TRUE
		}, &wa, 1));
}

static void test_nearest_available_workarea(void)
{
	WindowRect was[2] = {
		{ 0, 0, 800, 600 },
		{ 800, 0, 800, 600 },
	};
	WindowRecoveryWindow windows[2];
	WindowRecoveryResult results[2];
	WindowRecoveryInput in = { was, 2, windows, 2 };

	windows[0] = make_main(900, 100, 1);
	windows[1] = make_main(1700, 100, 1);
	window_recovery_plan(&in, results);
	g_assert_false(results[0].moved);
	g_assert_true(results[1].moved);
	g_assert_cmpint(results[1].rect.x, ==, 1553);
	g_assert_cmpint(results[1].rect.y, ==, 100);
}

static void test_saved_recovery_survives_restart(void)
{
	WindowRect wa = { 0, 0, 1280, 1024 };
	WindowRecoveryWindow windows[2];
	WindowRecoverySaved saved[2] = { { 0 } };
	WindowRecoveryResult results[2];
	WindowRecoveryInput in = { &wa, 1, windows, 2 };

	windows[0] = make_main(-230, 100, 1);
	windows[1] = make_main(500, 100, 1);
	saved[0] = (WindowRecoverySaved) { TRUE, 100, 300 };
	window_recovery_decide(&in, saved, results);
	g_assert_true(results[0].moved);
	g_assert_true(results[0].has_recovery);
	g_assert_cmpint(results[0].rect.x, ==, 100);
	g_assert_cmpint(results[0].rect.y, ==, 300);
	g_assert_cmpint(results[0].intended.x, ==, -230);
	g_assert_false(results[1].has_recovery);
	g_assert_cmpint(results[1].rect.x, ==, 500);
}

static void test_saved_recovery_rejects_collision(void)
{
	WindowRect wa = { 0, 0, 1280, 1024 };
	WindowRecoveryWindow windows[2];
	WindowRecoverySaved saved[2] = { { 0 } };
	WindowRecoveryResult results[2];
	WindowRecoveryInput in = { &wa, 1, windows, 2 };

	windows[0] = make_main(-230, 100, 1);
	windows[1] = make_main(100, 300, 1);
	saved[0] = (WindowRecoverySaved) { TRUE, 100, 300 };
	window_recovery_decide(&in, saved, results);
	g_assert_true(results[0].has_recovery);
	g_assert_cmpint(results[0].rect.x, ==, -212);
	g_assert_cmpint(results[1].rect.x, ==, 100);
	g_assert_cmpint(results[1].rect.y, ==, 300);
	g_assert_false(results[0].recovery.x <
		       results[1].rect.x + results[1].rect.width &&
		       results[1].rect.x < results[0].recovery.x +
		       results[0].recovery.width &&
		       results[0].recovery.y <
		       results[1].rect.y + results[1].rect.height &&
		       results[1].rect.y < results[0].recovery.y +
		       results[0].recovery.height);
}

static void test_accessible_intended_clears_recovery(void)
{
	WindowRect wa = { 0, 0, 1280, 1024 };
	WindowRecoveryWindow windows[1];
	WindowRecoverySaved saved[1] = { { TRUE, 100, 300 } };
	WindowRecoveryResult results[1];
	WindowRecoveryInput in = { &wa, 1, windows, 1 };

	windows[0] = make_main(50, 100, 1);
	window_recovery_decide(&in, saved, results);
	g_assert_false(results[0].moved);
	g_assert_false(results[0].has_recovery);
	g_assert_cmpint(results[0].rect.x, ==, 50);
	g_assert_cmpint(results[0].rect.y, ==, 100);
}

static void test_unusable_saved_recovery_recomputes_group(void)
{
	WindowRect wa = { 0, 0, 1280, 1024 };
	WindowRecoveryWindow windows[2];
	WindowRecoverySaved saved[2] = {
		{ TRUE, -900, -900 },
		{ TRUE, -900, -784 },
	};
	WindowRecoveryResult results[2];
	WindowRecoveryInput in = { &wa, 1, windows, 2 };

	windows[0] = make_window(100, -80, 275, 116,
				 WINDOW_RECOVERY_ROLE_PLAYER);
	windows[1] = make_window(100, 36, 275, 116,
				 WINDOW_RECOVERY_ROLE_EQUALIZER);
	window_recovery_decide(&in, saved, results);
	g_assert_true(results[0].moved);
	g_assert_true(results[1].moved);
	g_assert_true(results[0].has_recovery);
	g_assert_true(results[1].has_recovery);
	g_assert_cmpint(results[0].rect.y, ==, -7);
	g_assert_cmpint(results[1].rect.y, ==, 109);
	g_assert_cmpint(results[1].recovery.y - results[0].recovery.y, ==, 116);
}

static void test_saved_recovery_recomputes_after_scale_change(void)
{
	WindowRect wa = { 0, 0, 1280, 1024 };
	WindowRecoveryWindow windows[2];
	WindowRecoverySaved saved[2] = {
		{ TRUE, 100, 500 },
		{ TRUE, 100, 616 },
	};
	WindowRecoveryResult results[2];
	WindowRecoveryInput in = { &wa, 1, windows, 2 };

	windows[0] = make_main(100, -300, 2);
	windows[1] = make_window(100, -68, 550, 232,
				 WINDOW_RECOVERY_ROLE_EQUALIZER);
	windows[1].titlebar_height = 28;
	windows[1].drag_region = (WindowRect) { 100, -68, 550, 28 };
	windows[1].scale = 2;
	window_recovery_decide(&in, saved, results);
	g_assert_true(results[0].moved);
	g_assert_true(results[1].moved);
	g_assert_true(results[0].has_recovery);
	g_assert_true(results[1].has_recovery);
	g_assert_cmpint(results[1].recovery.y - results[0].recovery.y, ==, 232);
	g_assert_cmpint(results[0].recovery.x, ==, 100);
	g_assert_cmpint(results[1].recovery.x, ==, 100);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/window-recovery/accessible-threshold-controls",
			test_accessible_threshold_and_controls);
	g_test_add_func("/window-recovery/detached-minimal-move",
			test_detached_minimal_move_preserves_accessible);
	g_test_add_func("/window-recovery/docked-group-translates",
			test_docked_group_translates_together);
	g_test_add_func("/window-recovery/avoids-overlap-and-docking",
			test_group_avoids_overlap_and_new_docking);
	g_test_add_func("/window-recovery/oversized-player-priority",
			test_oversized_group_prioritizes_player);
	g_test_add_func("/window-recovery/nearest-workarea",
			test_nearest_available_workarea);
	g_test_add_func("/window-recovery/saved-recovery-survives-restart",
			test_saved_recovery_survives_restart);
	g_test_add_func("/window-recovery/saved-recovery-recomputes-scale",
			test_saved_recovery_recomputes_after_scale_change);
	g_test_add_func("/window-recovery/saved-recovery-rejects-collision",
			test_saved_recovery_rejects_collision);
	g_test_add_func("/window-recovery/accessible-clears-recovery",
			test_accessible_intended_clears_recovery);
	g_test_add_func("/window-recovery/unusable-saved-recomputes-group",
			test_unusable_saved_recovery_recomputes_group);
	return g_test_run();
}
