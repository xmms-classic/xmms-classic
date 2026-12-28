/* Headless cache tests for CoverViewerXP.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "cvr_chrome_fixture.h"

static void test_chrome_cache_steady_blit(void)
{
	ChromeFixture *f = chrome_fixture_new();
	CvrState *st = chrome_state_new(f);
	cairo_surface_t *out = target_new(800, 600);
	cairo_surface_t *plain = target_new(400, 300);
	CvrDrawWork work;

	cvr_stub_skin_clear_draws();
	cvr_draw_work_reset();
	paint_scaled(out, st, 800, 600, 2.0, 2.0);
	work = cvr_draw_work_get();
	g_assert_cmpuint(work.chrome_paints, ==, 1);
	g_assert_cmpuint(tile_source_draws(), ==, 8);

	cvr_stub_skin_clear_draws();
	cvr_draw_work_reset();
	paint_scaled(out, st, 800, 600, 2.0, 2.0);
	g_assert_cmpuint(cvr_draw_work_get().chrome_paints, ==, 0);
	g_assert_cmpuint(frame_or_control_draws(), ==, 0);

	cvr_stub_skin_clear_draws();
	cvr_draw_work_reset();
	for (gint i = 0; i < 3; i++)
	{
		paint_scaled(out, st, 800, 600, 2.0, 2.0);
		g_assert_cmpuint(cvr_draw_work_get().chrome_paints, ==, 0);
		g_assert_cmpuint(cvr_stub_draw_count(), ==, 0);
		g_assert_cmpuint(cvr_draw_work_get().surface_creates, ==, 0);
	}
	assert_target_matches_reference(st, out, 800, 600, 2.0, 2.0);

	paint_plain(plain, st, 400, 300);
	cvr_stub_skin_clear_draws();
	cvr_draw_work_reset();
	paint_plain(plain, st, 400, 300);
	g_assert_cmpuint(cvr_draw_work_get().chrome_paints, ==, 0);
	g_assert_cmpuint(cvr_stub_draw_count(), ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().surface_creates, ==, 0);
	assert_target_matches_reference(st, plain, 400, 300, 1.0, 1.0);

	cairo_surface_destroy(out);
	cairo_surface_destroy(plain);
	cvr_state_free(st);
	chrome_fixture_free(f);
}

static void test_chrome_cache_interior_updates(void)
{
	ChromeFixture *f = chrome_fixture_new();
	CvrState *st = chrome_state_new(f);
	cairo_surface_t *out = target_new(400, 300);
	cairo_surface_t *before = target_new(400, 300);

	st->cfg.show_index = FALSE;
	cvr_stub_skin_clear_draws();
	cvr_draw_work_reset();
	paint_plain(out, st, 400, 300);
	g_assert_cmpuint(tile_source_draws(), ==, 8);
	g_assert_cmpuint(cvr_draw_work_get().chrome_paints, ==, 1);

	cvr_window_set_cover(st, 2);
	cvr_load_wait(st);
	cvr_stub_skin_clear_draws();
	cvr_draw_work_reset();
	paint_plain(out, st, 400, 300);
	g_assert_cmpuint(cvr_draw_work_get().chrome_paints, ==, 0);
	g_assert_cmpuint(frame_or_control_draws(), ==, 0);
	assert_target_matches_reference(st, out, 400, 300, 1.0, 1.0);
	memcpy(cairo_image_surface_get_data(before),
	       cairo_image_surface_get_data(out),
	       cairo_image_surface_get_height(out) *
	       cairo_image_surface_get_stride(out));

	cvr_window_next_cover(st, 1);
	cvr_load_wait(st);
	cvr_stub_skin_clear_draws();
	cvr_draw_work_reset();
	paint_plain(out, st, 400, 300);
	g_assert_cmpuint(cvr_draw_work_get().chrome_paints, ==, 0);
	g_assert_cmpuint(frame_or_control_draws(), ==, 0);
	g_assert_true(memcmp(cairo_image_surface_get_data(before),
			     cairo_image_surface_get_data(out),
			     cairo_image_surface_get_height(out) *
			     cairo_image_surface_get_stride(out)) != 0);
	assert_target_matches_reference(st, out, 400, 300, 1.0, 1.0);

	cvr_stub_set_title("A very long song title that must scroll inside the band");
	st->title_scroll = 23;
	cvr_stub_skin_clear_draws();
	cvr_draw_work_reset();
	paint_plain(out, st, 400, 300);
	g_assert_cmpuint(cvr_draw_work_get().chrome_paints, ==, 0);
	g_assert_cmpuint(frame_or_control_draws(), ==, 0);
	assert_target_matches_reference(st, out, 400, 300, 1.0, 1.0);

	st->lyrics_visible = TRUE;
	st->lrc = cvr_lrc_parse("[00:01.00]first line\n[00:02.00]second line\n"
				"[00:03.00]third line\n");
	st->active_line = 1;
	st->lyrics_scroll = 1;
	cvr_stub_skin_clear_draws();
	cvr_draw_work_reset();
	paint_plain(out, st, 400, 300);
	g_assert_cmpuint(cvr_draw_work_get().chrome_paints, ==, 0);
	g_assert_cmpuint(frame_or_control_draws(), ==, 0);
	assert_target_matches_reference(st, out, 400, 300, 1.0, 1.0);

	cvr_lrc_free(st->lrc);
	st->lrc = cvr_lrc_parse("[00:01.00]replaced lyric A\n[00:02.00]replaced lyric B\n");
	st->lyrics_scroll = 0;
	st->active_line = 0;
	cvr_stub_skin_clear_draws();
	cvr_draw_work_reset();
	paint_plain(out, st, 400, 300);
	g_assert_cmpuint(cvr_draw_work_get().chrome_paints, ==, 0);
	g_assert_cmpuint(frame_or_control_draws(), ==, 0);
	assert_target_matches_reference(st, out, 400, 300, 1.0, 1.0);

	st->cfg.slideshow = TRUE;
	cvr_window_next_cover(st, 1);
	cvr_load_wait(st);
	cvr_stub_skin_clear_draws();
	cvr_draw_work_reset();
	paint_plain(out, st, 400, 300);
	g_assert_cmpuint(cvr_draw_work_get().chrome_paints, ==, 0);
	g_assert_cmpuint(frame_or_control_draws(), ==, 0);
	assert_target_matches_reference(st, out, 400, 300, 1.0, 1.0);

	paint_plain(out, st, 400, 300);
	paint_plain(out, st, 400, 300);
	assert_target_matches_reference(st, out, 400, 300, 1.0, 1.0);

	cairo_surface_destroy(before);
	cairo_surface_destroy(out);
	cvr_state_free(st);
	chrome_fixture_free(f);
}

static void test_chrome_cache_scaled_parity(void)
{
	static const struct { gint ww, wh; gdouble ls, ps; } cases[] = {
		{ 1200, 900, 3.0, 3.0 },
		{ 500, 400, 1.25, 1.25 },
		{ 800, 600, 2.0, 2.0 },
		{ 1000, 750, 2.5, 2.5 },
	};
	ChromeFixture *f = chrome_fixture_new();
	CvrState *st = chrome_state_new(f);

	st->lyrics_visible = TRUE;
	for (guint i = 0; i < G_N_ELEMENTS(cases); i++)
	{
		cairo_surface_t *out = target_new(cases[i].ww, cases[i].wh);

		paint_scaled(out, st, cases[i].ww, cases[i].wh, cases[i].ls,
			     cases[i].ps);
		cvr_stub_skin_clear_draws();
		cvr_draw_work_reset();
		paint_scaled(out, st, cases[i].ww, cases[i].wh, cases[i].ls,
			     cases[i].ps);
		g_assert_cmpuint(cvr_draw_work_get().chrome_paints, ==, 0);
		g_assert_cmpuint(frame_or_control_draws(), ==, 0);
		assert_target_matches_reference(st, out, cases[i].ww,
						cases[i].wh, cases[i].ls,
						cases[i].ps);
		cairo_surface_destroy(out);
	}

	cairo_surface_t *out = target_new(1200, 900);
	cfg.doublesize = 2;
	cvr_stub_skin_clear_draws();
	cvr_draw_work_reset();
	paint_scaled(out, st, 1200, 900, 3.0, 3.0);
	g_assert_cmpuint(cvr_draw_work_get().chrome_paints, ==, 1);
	assert_target_matches_reference(st, out, 1200, 900, 3.0, 3.0);
	cfg.doublesize = 0;
	cairo_surface_destroy(out);
	cvr_state_free(st);
	chrome_fixture_free(f);
}

void cvr_add_chrome_cache_tests(void)
{
	g_test_add_func("/coverviewerxp/chrome-cache-steady-blit",
			test_chrome_cache_steady_blit);
	g_test_add_func("/coverviewerxp/chrome-cache-interior-updates",
			test_chrome_cache_interior_updates);
	g_test_add_func("/coverviewerxp/chrome-cache-scaled-parity",
			test_chrome_cache_scaled_parity);
}
