/* Headless frame interaction seam tests for CoverViewerXP.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <glib.h>

#include "General/coverviewerxp/cvr_draw.h"
#include "General/coverviewerxp/cvr_frame.h"
#include "General/coverviewerxp/cvr_ui.h"
#include "cvr_frame_tests.h"
#include "cvr_stub_skin.h"

#define W 300
#define H 200

static CvrState *frame_state_new(gboolean skinned)
{
	CvrState *st = g_new0(CvrState, 1);

	st->cfg.show_title = FALSE;
	st->cfg.show_buttons = FALSE;
	st->cfg.show_index = FALSE;
	st->cfg.skinned = skinned;
	cvr_stub_skin_set(skinned);
	return st;
}

static void test_corner_hit_zones(void)
{
	GdkRectangle maximize, restore;
	CvrHit hit;

	cvr_frame_corner_rects(W, &maximize, &restore);
	g_assert_cmpint(maximize.x, ==, W - 19);
	g_assert_cmpint(maximize.y, ==, 0);
	g_assert_cmpint(maximize.width, ==, 9);
	g_assert_cmpint(maximize.height, ==, 13);
	g_assert_cmpint(restore.x, ==, W - 10);
	g_assert_cmpint(restore.y, ==, 0);
	g_assert_cmpint(restore.width, ==, 9);
	g_assert_cmpint(restore.height, ==, 13);

	hit = cvr_frame_hit(W - 15, 5, W, H, TRUE);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_MAXIMIZE);
	hit = cvr_frame_hit(W - 19, 0, W, H, TRUE);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_MAXIMIZE);
	hit = cvr_frame_hit(W - 11, 12, W, H, TRUE);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_MAXIMIZE);
	hit = cvr_frame_hit(W - 20, 5, W, H, TRUE);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NONE);
	hit = cvr_frame_hit(W - 15, 13, W, H, TRUE);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NONE);
	hit = cvr_frame_hit(W - 5, 5, W, H, TRUE);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_RESTORE);
	hit = cvr_frame_hit(W - 2, 12, W, H, TRUE);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_RESTORE);
	hit = cvr_frame_hit(W - 1, 5, W, H, TRUE);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NONE);
}

static void test_grip_hit_zone(void)
{
	CvrHit hit;

	hit = cvr_frame_hit(W - 15, H - 15, W, H, TRUE);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_RESIZE);
	hit = cvr_frame_hit(W - 1, H - 1, W, H, TRUE);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_RESIZE);
	hit = cvr_frame_hit(W - 16, H - 1, W, H, TRUE);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NONE);
	hit = cvr_frame_hit(W - 1, H - 16, W, H, TRUE);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NONE);
	hit = cvr_frame_hit(W - 8, H - 8, W, H, TRUE);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_RESIZE);
}

static void test_frame_hits_skinned_only(void)
{
	CvrState *st = frame_state_new(FALSE);
	CvrHit hit;

	hit = cvr_frame_hit(W - 15, 5, W, H, FALSE);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NONE);
	hit = cvr_frame_hit(W - 5, 5, W, H, FALSE);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NONE);
	hit = cvr_frame_hit(W - 5, H - 5, W, H, FALSE);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NONE);
	hit = cvr_draw_hit(st, W - 15, 5, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NONE);
	hit = cvr_draw_hit(st, W - 5, H - 5, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NONE);
	g_free(st);
	cvr_stub_skin_set(TRUE);
}

static void test_corner_precedence_and_drag_zone(void)
{
	CvrState *st = frame_state_new(TRUE);
	CvrLayout l;
	CvrHit hit;

	st->cfg.show_title = TRUE;
	cvr_layout_compute(st, W, H, &l);
	g_assert_cmpint(l.body_y, ==, l.frame_top + l.title_h);
	g_assert_true(cvr_frame_drag_zone(0, &l));
	g_assert_true(cvr_frame_drag_zone(l.frame_top - 1, &l));
	g_assert_true(cvr_frame_drag_zone(l.body_y - 1, &l));
	g_assert_false(cvr_frame_drag_zone(l.body_y, &l));

	hit = cvr_draw_hit(st, W - 15, 5, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_MAXIMIZE);
	hit = cvr_draw_hit(st, W - 5, 5, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_RESTORE);
	hit = cvr_draw_hit(st, W - 5, H - 5, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_RESIZE);
	g_free(st);
	cvr_stub_skin_set(TRUE);
}

static void test_size_save_restore_round_trip(void)
{
	CvrFrameSize size = { 0 };
	gint width = 400, height = 500;

	cvr_frame_restore(&size, &width, &height);
	g_assert_cmpint(width, ==, 275);
	g_assert_cmpint(height, ==, 290);

	cvr_frame_maximize(&size, 400, 500);
	g_assert_cmpint(size.saved_width, ==, 400);
	g_assert_cmpint(size.saved_height, ==, 500);
	g_assert_true(size.maximized);
	cvr_frame_maximize(&size, 1280, 980);
	cvr_frame_restore(&size, &width, &height);
	g_assert_cmpint(width, ==, 400);
	g_assert_cmpint(height, ==, 500);
	g_assert_false(size.maximized);

	cvr_frame_maximize(&size, width, height);
	cvr_frame_restore(&size, &width, &height);
	g_assert_cmpint(width, ==, 400);
	g_assert_cmpint(height, ==, 500);
}

static void test_grip_minimum_size(void)
{
	gint width, height;

	cvr_frame_resize_from(300, 280, -100, -100, &width, &height);
	g_assert_cmpint(width, ==, 250);
	g_assert_cmpint(height, ==, 230);
	cvr_frame_resize_from(300, 280, 50, 40, &width, &height);
	g_assert_cmpint(width, ==, 350);
	g_assert_cmpint(height, ==, 320);
	cvr_frame_resize_from(250, 230, -1, -1, &width, &height);
	g_assert_cmpint(width, ==, 250);
	g_assert_cmpint(height, ==, 230);
}

void cvr_add_frame_tests(void)
{
	g_test_add_func("/coverviewerxp/frame-corner-hits",
			test_corner_hit_zones);
	g_test_add_func("/coverviewerxp/frame-grip-hit",
			test_grip_hit_zone);
	g_test_add_func("/coverviewerxp/frame-hits-skinned-only",
			test_frame_hits_skinned_only);
	g_test_add_func("/coverviewerxp/frame-corner-precedence",
			test_corner_precedence_and_drag_zone);
	g_test_add_func("/coverviewerxp/frame-size-round-trip",
			test_size_save_restore_round_trip);
	g_test_add_func("/coverviewerxp/frame-grip-min-size",
			test_grip_minimum_size);
}
