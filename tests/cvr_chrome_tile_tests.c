/* Headless cache tests for CoverViewerXP.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "cvr_chrome_fixture.h"

static guint expect_chrome_repaint(CvrState *st, cairo_surface_t *out,
				   gint w, gint h)
{
	cvr_stub_skin_clear_draws();
	cvr_draw_work_reset();
	paint_plain(out, st, w, h);
	g_assert_cmpuint(cvr_draw_work_get().chrome_paints, ==, 1);
	guint tiles = tile_source_draws();

	cvr_stub_skin_clear_draws();
	cvr_draw_work_reset();
	paint_plain(out, st, w, h);
	g_assert_cmpuint(cvr_draw_work_get().chrome_paints, ==, 0);
	g_assert_cmpuint(frame_or_control_draws(), ==, 0);
	return tiles;
}

static void test_chrome_cache_invalidate(void)
{
	ChromeFixture *f = chrome_fixture_new();
	CvrState *st = chrome_state_new(f);
	cairo_surface_t *out = target_new(400, 300);

	paint_plain(out, st, 400, 300);
	paint_plain(out, st, 400, 300);
	g_assert_cmpuint(expect_chrome_repaint(st, out, 410, 300), ==, 0);

	cvr_stub_skin_reset();
	cvr_draw_work_reset();
	paint_plain(out, st, 410, 300);
	g_assert_cmpuint(cvr_draw_work_get().chrome_paints, ==, 1);
	g_assert_cmpuint(tile_source_draws(), ==, 8);
	cvr_stub_skin_clear_draws();
	cvr_draw_work_reset();
	paint_plain(out, st, 410, 300);
	g_assert_cmpuint(cvr_draw_work_get().chrome_paints, ==, 0);

	cfg.doublesize = 1;
	g_assert_cmpuint(expect_chrome_repaint(st, out, 410, 300), ==, 8);
	cfg.doublesize = 2;
	g_assert_cmpuint(expect_chrome_repaint(st, out, 410, 300), ==, 8);
	cfg.doublesize = 0;
	g_assert_cmpuint(expect_chrome_repaint(st, out, 410, 300), ==, 8);

	st->cfg.show_buttons = FALSE;
	expect_chrome_repaint(st, out, 410, 300);
	st->cfg.show_buttons = TRUE;
	expect_chrome_repaint(st, out, 410, 300);

	st->cfg.show_index = FALSE;
	expect_chrome_repaint(st, out, 410, 300);
	st->cfg.show_index = TRUE;
	expect_chrome_repaint(st, out, 410, 300);

	st->cfg.show_title = FALSE;
	expect_chrome_repaint(st, out, 410, 300);
	st->cfg.show_title = TRUE;
	expect_chrome_repaint(st, out, 410, 300);

	st->shuffle = TRUE;
	g_assert_cmpuint(expect_chrome_repaint(st, out, 410, 300), ==, 0);
	st->repeat = TRUE;
	g_assert_cmpuint(expect_chrome_repaint(st, out, 410, 300), ==, 0);

	st->cfg.show_index = FALSE;
	st->shuffle = FALSE;
	st->repeat = FALSE;
	cvr_stub_skin_clear_draws();
	paint_plain(out, st, 410, 300);
	gboolean found_off = FALSE;
	for (guint i = 0; i < cvr_stub_draw_count(); i++)
	{
		const CvrStubDraw *d = cvr_stub_draw(i);

		if (d->si == SKIN_SHUFREP && d->ysrc == 0)
			found_off = TRUE;
	}
	g_assert_true(found_off);

	cairo_surface_destroy(out);
	cvr_state_free(st);
	chrome_fixture_free(f);
}

static void test_chrome_cache_tiles_and_teardown(void)
{
	ChromeFixture *f = chrome_fixture_new();
	CvrState *st = chrome_state_new(f);
	cairo_surface_t *out = target_new(450, 350);
	guint live_before, live_warm;

	cvr_title_band_height(st->cfg.font);
	cvr_stub_skin_clear_draws();
	live_before = cvr_draw_live_surfaces();
	paint_plain(out, st, 400, 300);
	live_warm = cvr_draw_live_surfaces();
	g_assert_cmpuint(live_warm, ==, live_before + 10);
	g_assert_cmpuint(tile_source_draws(), ==, 8);

	cvr_stub_skin_clear_draws();
	for (gint i = 0; i < 3; i++)
	{
		cvr_draw_work_reset();
		paint_plain(out, st, 400, 300);
		g_assert_cmpuint(cvr_draw_work_get().surface_creates, ==, 0);
		g_assert_cmpuint(cvr_draw_live_surfaces(), ==, live_warm);
	}
	g_assert_cmpuint(tile_source_draws(), ==, 0);

	cvr_draw_work_reset();
	paint_plain(out, st, 420, 330);
	g_assert_cmpuint(cvr_draw_work_get().surface_creates, <=, 2);
	g_assert_cmpuint(cvr_draw_live_surfaces(), ==, live_warm);
	g_assert_cmpuint(tile_source_draws(), ==, 0);
	paint_plain(out, st, 420, 330);
	g_assert_cmpuint(cvr_draw_live_surfaces(), ==, live_warm);

	cvr_state_free(st);
	g_assert_cmpuint(cvr_draw_live_surfaces(), ==, live_before);

	cairo_surface_destroy(out);
	chrome_fixture_free(f);
}

void cvr_add_chrome_tile_tests(void)
{
	g_test_add_func("/coverviewerxp/chrome-cache-invalidate",
			test_chrome_cache_invalidate);
	g_test_add_func("/coverviewerxp/chrome-cache-tiles-and-teardown",
			test_chrome_cache_tiles_and_teardown);
}
