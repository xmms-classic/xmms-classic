/* Headless draw seam tests for the CoverViewerXP frame chrome.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <glib.h>
#include <cairo.h>

#include "General/coverviewerxp/cvr_draw.h"
#include "General/coverviewerxp/cvr_title.h"
#include "General/coverviewerxp/cvr_ui.h"
#include "cvr_draw_tests.h"
#include "cvr_stub_skin.h"

#define W 300
#define H 200

static CvrState *draw_state_new(void)
{
	CvrState *st = g_new0(CvrState, 1);

	st->cfg.show_title = FALSE;
	st->cfg.show_buttons = FALSE;
	st->cfg.show_index = FALSE;
	st->cfg.skinned = TRUE;
	cvr_stub_set_title(NULL);
	return st;
}

static cairo_t *draw_surface_new(void)
{
	cairo_surface_t *surface = cairo_image_surface_create(
		CAIRO_FORMAT_ARGB32, W, H);

	return cairo_create(surface);
}

static void expect_draw(guint *i, SkinIndex si, gint xsrc, gint ysrc,
			gint xdest, gint ydest, gint width, gint height)
{
	const CvrStubDraw *d = cvr_stub_draw((*i)++);

	g_assert_cmpint(d->si, ==, si);
	g_assert_cmpint(d->xsrc, ==, xsrc);
	g_assert_cmpint(d->ysrc, ==, ysrc);
	g_assert_cmpint(d->xdest, ==, xdest);
	g_assert_cmpint(d->ydest, ==, ydest);
	g_assert_cmpint(d->width, ==, width);
	g_assert_cmpint(d->height, ==, height);
}

static void test_frame_bands_layout(void)
{
	CvrState *st = draw_state_new();
	CvrLayout l;

	cvr_stub_skin_set(TRUE);
	cvr_layout_compute(st, W, H, &l);
	g_assert_cmpint(l.frame_top, ==, 18);
	g_assert_cmpint(l.frame_left, ==, 11);
	g_assert_cmpint(l.frame_right, ==, 19);
	g_assert_cmpint(l.frame_bottom, ==, 37);
	g_assert_cmpint(l.cover_x, ==, 11);
	g_assert_cmpint(l.cover_y, ==, 18);
	g_assert_cmpint(l.cover_w, ==, W - 11 - 19);
	g_assert_cmpint(l.body_h, ==, H - 18 - 37);
	g_free(st);

		st = draw_state_new();
	st->cfg.skinned = FALSE;
	cvr_layout_compute(st, W, H, &l);
	g_assert_cmpint(l.frame_top, ==, 0);
	g_assert_cmpint(l.frame_left, ==, 0);
	g_assert_cmpint(l.frame_right, ==, 0);
	g_assert_cmpint(l.frame_bottom, ==, 0);
	g_assert_cmpint(l.cover_x, ==, 0);
	g_assert_cmpint(l.cover_y, ==, 0);
	g_assert_cmpint(l.cover_w, ==, W);
	st->cfg.show_buttons = TRUE;
	cvr_layout_compute(st, W, H, &l);
	g_assert_cmpint(l.buttons[0].x, ==, 6);
	g_assert_cmpint(l.buttons[0].y, ==, l.body_y + l.body_h + 3);
	g_free(st);

		st = draw_state_new();
	cvr_stub_skin_set(FALSE);
	cvr_layout_compute(st, W, H, &l);
	g_assert_cmpint(l.frame_left, ==, 0);
	g_assert_cmpint(l.cover_x, ==, 0);
	g_free(st);
	cvr_stub_skin_set(TRUE);
}

static void test_frame_tile_sequence(void)
{
	CvrState *st = draw_state_new();
	cairo_t *cr = draw_surface_new();
	CvrLayout l;
	guint i = 0;
	gint x, y;
	const gint inner_r = W - 19;
	const gint inner_b = H - 37;

	st->cfg.skinned = TRUE;
	cvr_layout_compute(st, W, H, &l);
	cvr_draw_paint(st, cr, W, H);

	expect_draw(&i, SKIN_PLEDIT, 0, 0, 0, 0, 25, 18);
		for (x = 25; x + 25 <= inner_r; x += 25)
		expect_draw(&i, SKIN_PLEDIT, 127, 0, x, 0, 25, 18);
	if (x < inner_r)
		expect_draw(&i, SKIN_PLEDIT, 127, 0, x, 0, inner_r - x, 18);
	expect_draw(&i, SKIN_PLEDIT, 153, 0, W - 25, 0, 25, 18);
		for (y = 18; y + 29 <= inner_b; y += 29)
	{
		expect_draw(&i, SKIN_PLEDIT, 0, 42, 0, y, 11, 29);
		expect_draw(&i, SKIN_PLEDIT, 32, 42, inner_r, y, 19, 29);
	}
	if (y < inner_b)
	{
		expect_draw(&i, SKIN_PLEDIT, 0, 42, 0, y, 11, inner_b - y);
		expect_draw(&i, SKIN_PLEDIT, 32, 42, inner_r, y, 19,
			    inner_b - y);
	}
	expect_draw(&i, SKIN_PLEDIT, 0, 73, 0, inner_b, 11, 37);
		for (x = 11; x + 25 <= inner_r; x += 25)
		expect_draw(&i, SKIN_PLEDIT, 179, 1, x, inner_b, 25, 37);
	if (x < inner_r)
		expect_draw(&i, SKIN_PLEDIT, 179, 1, x, inner_b,
			    inner_r - x, 37);
		expect_draw(&i, SKIN_PLEDIT, 257, 72, W - 19, H - 38, 19, 38);

	g_assert_cmpuint(cvr_stub_draw_count(), ==, i);

	cairo_destroy(cr);
	g_free(st);
}

static void test_frame_theme_skinned(void)
{
	CvrState *st = draw_state_new();
	GdkRGBA bg, panel, fg, hi;
	gboolean skinned;

	cvr_stub_skin_set(TRUE);
	cvr_draw_theme(st, &skinned, &bg, &panel, &fg, &hi);
	g_assert_true(skinned);
		g_assert_cmpfloat(bg.red, ==, 0.0);
	g_assert_cmpfloat(bg.green, ==, 0.0);
	g_assert_cmpfloat(bg.blue, ==, 0.0);
	g_assert_cmpfloat(bg.alpha, ==, 1.0);
	g_assert_cmpfloat(panel.alpha, ==, 1.0);
	g_assert_cmpfloat(fg.alpha, ==, 1.0);
	g_assert_cmpfloat(hi.alpha, ==, 1.0);
		g_assert_true(cvr_stub_color_queries(SKIN_PLEDIT_NORMAL) > 0);
	g_assert_true(cvr_stub_color_queries(SKIN_PLEDIT_CURRENT) > 0);
	g_free(st);
}

static void test_frame_theme_and_hits_nonskinned(void)
{
	CvrState *st = draw_state_new();
	GdkRGBA bg, panel, fg, hi;
	gboolean skinned;
	CvrLayout l;
	CvrHit hit;

	st->cfg.skinned = FALSE;
	st->cfg.show_buttons = TRUE;
	cvr_draw_theme(st, &skinned, &bg, &bg, &fg, &hi);
	g_assert_false(skinned);
	g_assert_cmpfloat(bg.red, >, 0.0);
	g_assert_cmpfloat(bg.alpha, ==, 1.0);

	cvr_layout_compute(st, W, H, &l);
	hit = cvr_draw_hit(st, l.buttons[0].x + 5, l.buttons[0].y + 5, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_PREV);
	hit = cvr_draw_hit(st, l.buttons[4].x + 5, l.buttons[4].y + 5, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NEXT);
	hit = cvr_draw_hit(st, W - 1, H - 1, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NONE);
	g_free(st);
}

static void test_frame_hits_skinned_inset(void)
{
	CvrState *st = draw_state_new();
	CvrLayout l;
	CvrHit hit;

	st->cfg.skinned = TRUE;
	st->cfg.show_buttons = TRUE;
	cvr_stub_skin_set(TRUE);
	cvr_layout_compute(st, W, H, &l);
	g_assert_true(l.controls);
	/* Skinned transport lives on the bottom bar strip, not buttons row. */
	g_assert_cmpint(l.transport.x, ==, 11);
	g_assert_cmpint(l.transport.y, ==, H - 31);
	g_assert_cmpint(l.transport.width, ==, 114);
	g_assert_cmpint(l.transport.height, ==, 18);
	hit = cvr_draw_hit(st, 16, H - 31 + 8, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_PREV);
		hit = cvr_draw_hit(st, 5, 5, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NONE);
	hit = cvr_draw_hit(st, W - 5, H - 5, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_RESIZE);
	g_free(st);
}

static void test_controls_layout(void)
{
	CvrState *st = draw_state_new();
	CvrLayout l;

	cvr_stub_skin_set(TRUE);
	st->cfg.show_buttons = TRUE;
	cvr_layout_compute(st, W, H, &l);
	g_assert_true(l.controls);
	g_assert_cmpint(l.transport.x, ==, 11);
	g_assert_cmpint(l.transport.y, ==, H - 31);
	g_assert_cmpint(l.eject.x, ==, 130);
	g_assert_cmpint(l.eject.y, ==, H - 31);
	g_assert_cmpint(l.eject.width, ==, 22);
	g_assert_cmpint(l.eject.height, ==, 16);
	g_assert_cmpint(l.shuffle.x, ==, W - 93);
	g_assert_cmpint(l.shuffle.y, ==, H - 31);
	g_assert_cmpint(l.shuffle.width, ==, 46);
	g_assert_cmpint(l.shuffle.height, ==, 15);
	g_assert_cmpint(l.repeat.x, ==, W - 47);
	g_assert_cmpint(l.repeat.y, ==, H - 31);
	g_assert_cmpint(l.repeat.width, ==, 28);
	g_assert_cmpint(l.repeat.height, ==, 15);

	/* Off unless buttons are enabled and the window is skinned. */
	st->cfg.show_buttons = FALSE;
	cvr_layout_compute(st, W, H, &l);
	g_assert_false(l.controls);
	st->cfg.show_buttons = TRUE;
	st->cfg.skinned = FALSE;
	cvr_layout_compute(st, W, H, &l);
	g_assert_false(l.controls);
	st->cfg.skinned = TRUE;
	cvr_stub_skin_set(FALSE);
	cvr_layout_compute(st, W, H, &l);
	g_assert_false(l.controls);
	g_free(st);
	cvr_stub_skin_set(TRUE);
}

static void test_controls_draw_sequence(void)
{
	CvrState *st = draw_state_new();
	cairo_t *cr = draw_surface_new();
	guint i;

	st->cfg.show_buttons = TRUE;
	cvr_draw_paint(st, cr, W, H);
	i = cvr_stub_draw_count() - 5;
	expect_draw(&i, SKIN_CBUTTONS, 0, 0, 11, H - 31, 114, 18);
	expect_draw(&i, SKIN_MAIN, 164, 88, W - 93, H - 30, 74, 19);
	expect_draw(&i, SKIN_CBUTTONS, 114, 0, 130, H - 31, 22, 16);
	expect_draw(&i, SKIN_SHUFREP, 28, 0, W - 93, H - 31, 46, 15);
	expect_draw(&i, SKIN_SHUFREP, 0, 0, W - 47, H - 31, 28, 15);
	g_assert_cmpuint(cvr_stub_draw_count(), ==, i);

	/* On state picks the lit row of shufrep.bmp. */
	cvr_stub_skin_reset();
	st->shuffle = TRUE;
	st->repeat = TRUE;
	cvr_draw_paint(st, cr, W, H);
	/* Frame tiles precede the five control-bar draws. */
	i = cvr_stub_draw_count() - 5;
	expect_draw(&i, SKIN_CBUTTONS, 0, 0, 11, H - 31, 114, 18);
	expect_draw(&i, SKIN_MAIN, 164, 88, W - 93, H - 30, 74, 19);
	expect_draw(&i, SKIN_CBUTTONS, 114, 0, 130, H - 31, 22, 16);
	expect_draw(&i, SKIN_SHUFREP, 28, 30, W - 93, H - 31, 46, 15);
	expect_draw(&i, SKIN_SHUFREP, 0, 30, W - 47, H - 31, 28, 15);
	g_assert_cmpuint(cvr_stub_draw_count(), ==, i);

	/* No control bar without buttons, a skin, or skinned config. */
	cvr_stub_skin_reset();
	st->cfg.show_buttons = FALSE;
	cvr_draw_paint(st, cr, W, H);
	g_assert_cmpuint(cvr_stub_draw_count(), >, 0);
	i = cvr_stub_draw_count();
	while (i-- > 0)
		g_assert_true(cvr_stub_draw(i)->si != SKIN_CBUTTONS &&
			      cvr_stub_draw(i)->si != SKIN_SHUFREP &&
			      cvr_stub_draw(i)->si != SKIN_MAIN);
	cvr_stub_skin_reset();
	st->cfg.show_buttons = TRUE;
	st->cfg.skinned = FALSE;
	cvr_draw_paint(st, cr, W, H);
	g_assert_cmpuint(cvr_stub_draw_count(), ==, 0);

	cairo_destroy(cr);
	g_free(st);
}

static void test_controls_hits(void)
{
	CvrState *st = draw_state_new();
	CvrLayout l;
	CvrHit hit;

	st->cfg.show_buttons = TRUE;
	cvr_stub_skin_set(TRUE);
	cvr_layout_compute(st, W, H, &l);
	hit = cvr_draw_hit(st, l.eject.x + 5, l.eject.y + 5, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_EJECT);
	hit = cvr_draw_hit(st, l.shuffle.x + 10, l.shuffle.y + 5, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_SHUFFLE);
	hit = cvr_draw_hit(st, l.repeat.x + 10, l.repeat.y + 5, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_REPEAT);
	hit = cvr_draw_hit(st, l.transport.x + 28, l.transport.y + 8, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_PLAY);
	hit = cvr_draw_hit(st, l.transport.x + 97, l.transport.y + 8, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NEXT);
	/* Gaps between the skinned controls are dead zones. */
	hit = cvr_draw_hit(st, l.transport.x + 115, l.transport.y + 8, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NONE);
	hit = cvr_draw_hit(st, W - 19, H - 10, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NONE);

	/* Skinned-gated: no hits without buttons, or without a skin. */
	st->cfg.show_buttons = FALSE;
	hit = cvr_draw_hit(st, l.eject.x + 5, l.eject.y + 5, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NONE);
	st->cfg.show_buttons = TRUE;
	st->cfg.skinned = FALSE;
	cvr_stub_skin_set(FALSE);
	hit = cvr_draw_hit(st, l.eject.x + 5, l.eject.y + 5, W, H);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_NONE);
	g_free(st);
	cvr_stub_skin_set(TRUE);
}


static void test_title_band_geometry(void)
{
	CvrState *st = draw_state_new();
	CvrLayout l;
	gint band_h;

	st->cfg.show_title = TRUE;
	band_h = cvr_title_band_height(st->cfg.font);
	g_assert_cmpint(band_h, >=, 22);
	cvr_layout_compute(st, W, H, &l);
	g_assert_cmpint(l.title_h, ==, band_h);
	g_assert_cmpint(l.body_y, ==, 18 + band_h);
	g_assert_cmpint(l.cover_y, ==, l.body_y);
	g_assert_cmpint(l.cover_h, ==, H - 18 - 37 - band_h);
	g_free(st);

		st = draw_state_new();
	cvr_layout_compute(st, W, H, &l);
	g_assert_cmpint(l.title_h, ==, 0);
	g_free(st);

		st = draw_state_new();
	st->cfg.skinned = FALSE;
	st->cfg.show_title = TRUE;
	cvr_layout_compute(st, W, H, &l);
	g_assert_cmpint(l.title_h, ==, 22);
	g_free(st);
}

static void test_title_lyrics_icon_in_band(void)
{
	CvrState *st = draw_state_new();
	CvrLayout l;

	st->cfg.show_title = TRUE;
	st->cfg.lyrics_enabled = TRUE;
	cvr_layout_compute(st, W, H, &l);
	g_assert_cmpint(l.lyrics_icon.x, ==, W - 19 - 20);
	g_assert_cmpint(l.lyrics_icon.y, >=, l.frame_top);
	g_assert_cmpint(l.lyrics_icon.y + l.lyrics_icon.height, <=,
			l.frame_top + l.title_h);
	st->cfg.skinned = FALSE;
	cvr_layout_compute(st, W, H, &l);
	g_assert_cmpint(l.lyrics_icon.y, ==, 3);
	g_free(st);
}

static void test_title_paint_no_tiles(void)
{
	CvrState *st = draw_state_new();
	cairo_t *cr = draw_surface_new();
	cairo_surface_t *surface;
	guint frame_count;
	guint *pixels;
	gint band_h;

	st->cfg.show_title = TRUE;
	cvr_stub_skin_reset();
	cvr_draw_paint(st, cr, W, H);
	frame_count = cvr_stub_draw_count();

		cairo_destroy(cr);
	cvr_stub_skin_reset();
	cr = draw_surface_new();
	st->cfg.show_title = FALSE;
	cvr_draw_paint(st, cr, W, H);
	g_assert_cmpuint(cvr_stub_draw_count(), ==, frame_count);

		band_h = cvr_title_band_height(st->cfg.font);
	cairo_destroy(cr);
	cvr_stub_skin_reset();
	cr = draw_surface_new();
	st->cfg.show_title = TRUE;
	cvr_draw_paint(st, cr, W, H);
	surface = cairo_get_target(cr);
	cairo_surface_flush(surface);
	pixels = (guint *) cairo_image_surface_get_data(surface);
		g_assert_cmpuint((guint) pixels[(18 + band_h / 2) * W + 40], ==,
			 0xFF000000u);
	g_assert_cmpuint((guint) pixels[(18 + band_h - 1) * W + 40], !=,
			 0xFF000000u);

	cairo_destroy(cr);
	g_free(st);
}

static void test_title_scroll_overflow(void)
{
	CvrState *st = draw_state_new();
	gboolean changed;
	gint i;

	st->cfg.show_title = TRUE;
	cvr_stub_set_title("A Very Long Song Title That Overflows The Band");
	changed = cvr_title_advance(st, W);
	g_assert_true(changed);
	g_assert_cmpint(st->title_scroll, >, 0);
	for (i = 0; i < 500; i++)
		cvr_title_advance(st, W);
		g_assert_cmpint(st->title_scroll, >=, 0);
	g_assert_cmpint(st->title_scroll, <, cvr_title_cycle_width(st->cfg.font,
								 "A Very Long Song Title That Overflows The Band"));

		cvr_title_reset(st);
	cvr_stub_set_title("Short");
	g_assert_false(cvr_title_advance(st, W));
	g_assert_cmpint(st->title_scroll, ==, 0);
	g_free(st);
}

static void test_title_scroll_reset(void)
{
	CvrState *st = draw_state_new();

	st->cfg.show_title = TRUE;
	cvr_stub_set_title("A Very Long Song Title That Overflows The Band");
	cvr_title_advance(st, W);
	g_assert_cmpint(st->title_scroll, >, 0);
	cvr_title_reset(st);
	g_assert_cmpint(st->title_scroll, ==, 0);

	st->title_scroll = 17;
	st->cfg.skinned = FALSE;
		g_assert_true(cvr_title_advance(st, W));
	g_assert_cmpint(st->title_scroll, ==, 0);
	g_assert_false(cvr_title_advance(st, W));
	g_free(st);
}

void cvr_add_draw_tests(void)
{
	g_test_add_func("/coverviewerxp/frame-bands-layout",
			test_frame_bands_layout);
	g_test_add_func("/coverviewerxp/frame-tile-sequence",
			test_frame_tile_sequence);
	g_test_add_func("/coverviewerxp/frame-theme-skinned",
			test_frame_theme_skinned);
	g_test_add_func("/coverviewerxp/frame-theme-hits-nonskinned",
			test_frame_theme_and_hits_nonskinned);
	g_test_add_func("/coverviewerxp/frame-hits-skinned-inset",
			test_frame_hits_skinned_inset);
	g_test_add_func("/coverviewerxp/controls-layout", test_controls_layout);
	g_test_add_func("/coverviewerxp/controls-draw-sequence",
			test_controls_draw_sequence);
	g_test_add_func("/coverviewerxp/controls-hits", test_controls_hits);
	g_test_add_func("/coverviewerxp/title-band-geometry",
			test_title_band_geometry);
	g_test_add_func("/coverviewerxp/title-lyrics-icon-in-band",
			test_title_lyrics_icon_in_band);
	g_test_add_func("/coverviewerxp/title-paint-no-tiles",
			test_title_paint_no_tiles);
	g_test_add_func("/coverviewerxp/title-scroll-overflow",
			test_title_scroll_overflow);
	g_test_add_func("/coverviewerxp/title-scroll-reset",
			test_title_scroll_reset);
	cvr_add_frame_tests();
}
