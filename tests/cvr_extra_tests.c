/* Headless lyrics thumb seam tests for CoverViewerXP.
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
#include "General/coverviewerxp/cvr_thumb.h"
#include "General/coverviewerxp/cvr_title.h"
#include "General/coverviewerxp/cvr_ui.h"
#include "cvr_extra_tests.h"
#include "cvr_stub_skin.h"

#define W 300
#define H 200
#define LYRIC_LINES 40

static void line_unref(gpointer data)
{
	CvrLrcLine *line = data;

	if (line)
	{
		g_free(line->text);
		g_free(line);
	}
}

static CvrLrc *extra_lrc_new(gint count)
{
	CvrLrc *lrc = g_new0(CvrLrc, 1);
	gint i;

	lrc->lines = g_ptr_array_new_with_free_func(line_unref);
	lrc->tags = g_hash_table_new(g_str_hash, g_str_equal);
	for (i = 0; i < count; i++)
	{
		CvrLrcLine *line = g_new0(CvrLrcLine, 1);

		line->text = g_strdup_printf("Line %d", i + 1);
		g_ptr_array_add(lrc->lines, line);
	}
	return lrc;
}

static CvrState *extra_state_new(CvrLrc *lrc)
{
	CvrState *st = g_new0(CvrState, 1);

	st->cfg.show_title = FALSE;
	st->cfg.show_buttons = FALSE;
	st->cfg.show_index = FALSE;
	st->cfg.skinned = TRUE;
	st->cfg.lyrics_enabled = TRUE;
	st->lyrics_visible = TRUE;
	st->lrc = lrc;
	cvr_stub_set_title(NULL);
	cvr_stub_skin_set(TRUE);
	return st;
}

static cairo_t *extra_surface_new(void)
{
	cairo_surface_t *surface = cairo_image_surface_create(
		CAIRO_FORMAT_ARGB32, W, H);

	return cairo_create(surface);
}

static const CvrStubDraw *find_thumb_draw(guint *matches)
{
	guint i, count = cvr_stub_draw_count();
	const CvrStubDraw *found = NULL;

	*matches = 0;
	for (i = 0; i < count; i++)
	{
		const CvrStubDraw *d = cvr_stub_draw(i);

		if (d->si == SKIN_PLEDIT && d->xsrc == 52 && d->ysrc == 53)
		{
			(*matches)++;
			found = d;
		}
	}
	return found;
}

static void test_lyrics_thumb_geometry(void)
{
	CvrLrc *lrc = extra_lrc_new(LYRIC_LINES);
	CvrState *st = extra_state_new(lrc);
	cairo_t *cr = extra_surface_new();
	CvrLayout l;
	const CvrStubDraw *thumb;
	guint matches;
	gint min_y, max_y;

	cvr_stub_skin_reset();
	cvr_layout_compute(st, W, H, &l);
	g_assert_cmpint(l.lyrics_w, >, 0);
	g_assert_cmpint(l.index_h, ==, 0);
	cvr_draw_paint(st, cr, W, H);
	thumb = find_thumb_draw(&matches);
	g_assert_cmpuint(matches, ==, 1);
	g_assert_nonnull(thumb);
	g_assert_cmpint(thumb->xsrc, ==, 52);
	g_assert_cmpint(thumb->ysrc, ==, 53);
	g_assert_cmpint(thumb->xdest, ==, W - 15);
	g_assert_cmpint(thumb->width, ==, 8);
	g_assert_cmpint(thumb->height, ==, 18);
	min_y = l.body_y;
	max_y = l.body_y + l.body_h - 18;
	g_assert_cmpint(thumb->ydest, >=, min_y);
	g_assert_cmpint(thumb->ydest, <=, max_y);
	g_assert_cmpint(thumb->ydest, ==, min_y);

	cairo_destroy(cr);
	g_free(st);
	cvr_lrc_free(lrc);
}

static void test_lyrics_thumb_scrolls(void)
{
	CvrLrc *lrc = extra_lrc_new(LYRIC_LINES);
	CvrState *st = extra_state_new(lrc);
	cairo_t *cr = extra_surface_new();
	CvrLayout l;
	const CvrStubDraw *thumb;
	guint matches;
	gint top_y, mid_y, low_y;

	cvr_layout_compute(st, W, H, &l);
	cvr_stub_skin_reset();
	cvr_draw_paint(st, cr, W, H);
	thumb = find_thumb_draw(&matches);
	g_assert_cmpuint(matches, ==, 1);
	top_y = thumb->ydest;

	st->lyrics_scroll = 12;
	cvr_stub_skin_reset();
	cvr_draw_paint(st, cr, W, H);
	thumb = find_thumb_draw(&matches);
	g_assert_cmpuint(matches, ==, 1);
	mid_y = thumb->ydest;
	g_assert_cmpint(mid_y, >, top_y);

	st->lyrics_scroll = LYRIC_LINES - 1;
	cvr_stub_skin_reset();
	cvr_draw_paint(st, cr, W, H);
	thumb = find_thumb_draw(&matches);
	g_assert_cmpuint(matches, ==, 1);
	low_y = thumb->ydest;
	g_assert_cmpint(low_y, >, mid_y);
	g_assert_cmpint(low_y, ==, l.body_y + l.body_h - 18);

	/* Negative and out-of-range scroll clamp to the track ends. */
	st->lyrics_scroll = -5;
	cvr_stub_skin_reset();
	cvr_draw_paint(st, cr, W, H);
	thumb = find_thumb_draw(&matches);
	g_assert_cmpint(thumb->ydest, ==, top_y);

	cairo_destroy(cr);
	g_free(st);
	cvr_lrc_free(lrc);
}

static void test_lyrics_thumb_hidden(void)
{
	CvrLrc *lrc = extra_lrc_new(LYRIC_LINES);
	CvrState *st = extra_state_new(lrc);
	cairo_t *cr = extra_surface_new();
	CvrCoverList covers = { 0 };
	GPtrArray *paths = g_ptr_array_new_with_free_func(g_free);
	guint matches;

	cvr_stub_skin_reset();
	cvr_draw_paint(st, cr, W, H);
	find_thumb_draw(&matches);
	g_assert_cmpuint(matches, ==, 1);

	/* Lyrics hidden. */
	st->lyrics_visible = FALSE;
	cvr_stub_skin_reset();
	cvr_draw_paint(st, cr, W, H);
	find_thumb_draw(&matches);
	g_assert_cmpuint(matches, ==, 0);
	st->lyrics_visible = TRUE;

	/* Non-skinned config even with a skin present. */
	st->cfg.skinned = FALSE;
	cvr_stub_skin_reset();
	cvr_draw_paint(st, cr, W, H);
	find_thumb_draw(&matches);
	g_assert_cmpuint(matches, ==, 0);
	g_assert_cmpuint(cvr_stub_draw_count(), ==, 0);
	st->cfg.skinned = TRUE;

	/* Skinned config but no active skin. */
	cvr_stub_skin_set(FALSE);
	cvr_stub_skin_reset();
	cvr_draw_paint(st, cr, W, H);
	find_thumb_draw(&matches);
	g_assert_cmpuint(matches, ==, 0);
	cvr_stub_skin_set(TRUE);

	/* Index strip active with more than one cover. */
	g_ptr_array_add(paths, g_strdup("cvr-missing-a.png"));
	g_ptr_array_add(paths, g_strdup("cvr-missing-b.png"));
	covers.paths = paths;
	st->covers = &covers;
	st->cfg.show_index = TRUE;
	cvr_stub_skin_reset();
	cvr_draw_paint(st, cr, W, H);
	find_thumb_draw(&matches);
	g_assert_cmpuint(matches, ==, 0);

	/* One cover keeps the index strip off, so the thumb returns. */
	g_ptr_array_set_size(paths, 1);
	cvr_stub_skin_reset();
	cvr_draw_paint(st, cr, W, H);
	find_thumb_draw(&matches);
	g_assert_cmpuint(matches, ==, 1);

	g_ptr_array_free(paths, TRUE);
	cairo_destroy(cr);
	g_free(st);
	cvr_lrc_free(lrc);
}

static void test_title_text_uses_theme_color(void)
{
	CvrState *st = extra_state_new(NULL);
	cairo_t *cr = extra_surface_new();
	cairo_surface_t *surface;
	guint *pixels;
	gint band_h, x, y, colored = 0;

	st->cfg.show_title = TRUE;
	band_h = cvr_title_band_height(st->cfg.font);
	cvr_stub_skin_reset();
	cvr_draw_paint(st, cr, W, H);
	surface = cairo_get_target(cr);
	cairo_surface_flush(surface);
	pixels = (guint *) cairo_image_surface_get_data(surface);
	for (y = 19; y < 18 + band_h - 1; y++)
	{
		for (x = 12; x < W - 40; x++)
		{
			if (pixels[y * W + x] != 0xFF000000u)
				colored++;
		}
	}
	g_assert_cmpint(colored, >, 0);
	cairo_destroy(cr);
	g_free(st);
}

static void test_skinned_body_fills_frame(void)
{
	CvrState *st = extra_state_new(NULL);
	CvrLayout l;

	st->cfg.show_buttons = TRUE;
	cvr_layout_compute(st, W, H, &l);
	g_assert_cmpint(l.buttons_h, ==, 0);
	g_assert_cmpint(l.body_y + l.body_h, ==, H - l.frame_bottom);
	g_assert_cmpint(l.index_y, ==, l.buttons_y);
	g_assert_true(l.controls);
	st->cfg.skinned = FALSE;
	cvr_layout_compute(st, W, H, &l);
	g_assert_cmpint(l.buttons_h, >, 0);
	g_free(st);
}

static void test_title_clips_before_lyrics_icon(void)
{
	CvrState *st = extra_state_new(NULL);
	cairo_t *cr = extra_surface_new();
	cairo_surface_t *surface;
	guint *pixels;
	gint band_h, x, y, left_pixels = 0, icon_pixels = 0;

	st->cfg.show_title = TRUE;
	st->lyrics_visible = FALSE;
	st->title_scroll = 7;
	cvr_stub_set_title("A Very Long Song Title That Overflows The Band");
	band_h = cvr_title_band_height(st->cfg.font);
	cvr_stub_skin_reset();
	cvr_draw_paint(st, cr, W, H);
	surface = cairo_get_target(cr);
	cairo_surface_flush(surface);
	pixels = (guint *) cairo_image_surface_get_data(surface);
	for (y = 19; y < 18 + band_h - 1; y++)
	{
		for (x = 12; x < W - 19 - 20; x++)
		{
			if (pixels[y * W + x] != 0xFF000000u)
				left_pixels++;
		}
		for (x = W - 19 - 20; x < W - 19; x++)
		{
			if (pixels[y * W + x] != 0xFF000000u)
				icon_pixels++;
		}
	}
	g_assert_cmpint(left_pixels, >, 0);
	g_assert_cmpint(icon_pixels, ==, 0);
	cairo_destroy(cr);
	g_free(st);
}

void cvr_add_extra_tests(void)
{
	g_test_add_func("/coverviewerxp/lyrics-thumb-geometry",
			test_lyrics_thumb_geometry);
	g_test_add_func("/coverviewerxp/lyrics-thumb-scrolls",
			test_lyrics_thumb_scrolls);
	g_test_add_func("/coverviewerxp/lyrics-thumb-hidden",
			test_lyrics_thumb_hidden);
	g_test_add_func("/coverviewerxp/title-text-color",
			test_title_text_uses_theme_color);
	g_test_add_func("/coverviewerxp/skinned-body-fills-frame",
			test_skinned_body_fills_frame);
	g_test_add_func("/coverviewerxp/title-clips-before-icon",
			test_title_clips_before_lyrics_icon);
}
