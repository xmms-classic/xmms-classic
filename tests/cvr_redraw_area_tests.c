/* Production dirty-area redraw backing tests for CoverViewerXP.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <glib.h>
#include <cairo.h>
#include <string.h>

#include "General/coverviewerxp/cvr_dirty.h"
#include "General/coverviewerxp/cvr_draw.h"
#include "General/coverviewerxp/cvr_scale.h"
#include "General/coverviewerxp/cvr_ui.h"
#include "xmms/widget.h"
#include "xmms/skinnedwin.h"
#include "xmms/vis.h"
#include "xmms/main.h"
#include "cvr_dirty_fixture.h"
#include "cvr_draw_work.h"
#include "cvr_stub_skin.h"

static cairo_surface_t *target_surface_new(gint w, gint h)
{
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
	cairo_t *cr = cairo_create(s);

	cairo_set_source_rgb(cr, 0.2, 0.5, 0.7);
	cairo_paint(cr);
	cairo_destroy(cr);
	return s;
}

static void paint_scaled_to(cairo_surface_t *s, CvrState *st, gint ww, gint wh,
			    gdouble lscale, gdouble phys)
{
	cairo_t *cr = cairo_create(s);

	cvr_draw_paint_scaled(st, cr, ww, wh, lscale, phys);
	g_assert_cmpint(cairo_status(cr), ==, CAIRO_STATUS_SUCCESS);
	cairo_destroy(cr);
	cairo_surface_flush(s);
}

static void paint_plain_to(cairo_surface_t *s, CvrState *st, gint w, gint h)
{
	cairo_t *cr = cairo_create(s);

	cvr_draw_paint(st, cr, w, h);
	g_assert_cmpint(cairo_status(cr), ==, CAIRO_STATUS_SUCCESS);
	cairo_destroy(cr);
	cairo_surface_flush(s);
}

static void assert_surfaces_equal(cairo_surface_t *a, cairo_surface_t *b, gint w, gint h)
{
	cairo_surface_flush(a);
	cairo_surface_flush(b);
	gint sa = cairo_image_surface_get_stride(a);
	gint sb = cairo_image_surface_get_stride(b);
	const guint8 *pa = cairo_image_surface_get_data(a);
	const guint8 *pb = cairo_image_surface_get_data(b);

	for (gint y = 0; y < h; y++)
		for (gint x = 0; x < w; x++)
			g_assert_cmphex(((const guint32 *) (pa + y * sa))[x], ==,
					((const guint32 *) (pb + y * sb))[x]);
}

static void assert_rect_eq(const GdkRectangle *a, const GdkRectangle *b)
{
	g_assert_cmpint(a->x, ==, b->x);
	g_assert_cmpint(a->y, ==, b->y);
	g_assert_cmpint(a->width, ==, b->width);
	g_assert_cmpint(a->height, ==, b->height);
}

static CvrLrc *lyrics_12(void)
{
	return cvr_lrc_parse("[00:00.00]Lyric row 0\n[00:01.00]Lyric row 1\n"
			     "[00:02.00]Lyric row 2\n[00:03.00]Lyric row 3\n"
			     "[00:04.00]Lyric row 4\n[00:05.00]Lyric row 5\n"
			     "[00:06.00]Lyric row 6\n[00:07.00]Lyric row 7\n"
			     "[00:08.00]Lyric row 8\n[00:09.00]Lyric row 9\n"
			     "[00:10.00]Lyric row 10\n[00:11.00]Lyric row 11\n");
}

static void test_redraw_area_scaled_partial(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	cairo_surface_t *out, *ref;
	CvrLayout l;
	GdkRectangle sr, wr, lr, lwr, cover_w, index_w;
	gdouble lscale, phys;
	gint ww = 600, wh = 460, sw, sh, line_h, old_active, old_scroll, icon_px;

	cvr_lrc_free(st->lrc);
	st->lrc = lyrics_12();
	st->active_line = 1;
	st->lyrics_scroll = 0;
	cfg.doublesize = 1;
	lscale = cvr_window_lscale(st);
	phys = (gdouble) cvr_window_skin_scale(st);
	cvr_draw_work_set_widget_size(ww, wh);
	cvr_skin_size_from_widget(ww, wh, lscale, &sw, &sh);
	cvr_layout_compute(st, sw, sh, &l);
	g_assert_cmpint(l.lyrics_w, >, 40);
	g_assert_cmpint(l.index_h, >, 0);

	out = target_surface_new(ww, wh);
	ref = target_surface_new(ww, wh);
	cvr_window_redraw(st);
	paint_scaled_to(out, st, ww, wh, lscale, phys);
	g_assert_true(st->paint_backing_valid);
	g_assert_false(st->redraw_full_pending);

	cairo_surface_destroy(out);
	out = target_surface_new(ww, wh);
	cvr_stub_set_title("Repainted title text for dirty area verification 12345");
	st->title_scroll = 5;
	g_assert_true(cvr_title_dirty_rect(&l, sw, &sr));
	cvr_dirty_rect_to_widget(&sr, lscale, &wr);
	cvr_window_redraw_area(st, wr.x, wr.y, wr.width, wr.height);
	g_assert_true(st->redraw_area_pending);
	g_assert_false(st->redraw_full_pending);
	assert_rect_eq(&st->redraw_area, &wr);

	cvr_draw_work_reset();
	paint_scaled_to(out, st, ww, wh, lscale, phys);
	g_assert_false(st->redraw_area_pending);
	icon_px = MAX(1, (gint) (16 * phys + 0.5));
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().index_thumb_paints, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().blit_ops, <=, 1);
	if (cvr_draw_work_get().blit_ops == 1)
		g_assert_cmpint(cvr_draw_work_get().last_blit_w, ==, icon_px);

	cvr_window_redraw(st);
	paint_scaled_to(ref, st, ww, wh, lscale, phys);
	assert_surfaces_equal(out, ref, ww, wh);

	cairo_surface_destroy(out);
	out = target_surface_new(ww, wh);
	old_active = st->active_line;
	old_scroll = st->lyrics_scroll;
	st->active_line = 4;
	line_h = cvr_lyric_line_height(st->cfg.font);
	g_assert_true(cvr_lyric_change_dirty_rect(st, &l, sw, TRUE, old_active,
						  old_scroll, line_h, &lr));
	cvr_dirty_rect_to_widget(&lr, lscale, &lwr);
	cvr_window_redraw_area(st, lwr.x, lwr.y, lwr.width, lwr.height);
	cvr_window_redraw_area(st, lwr.x + 2, lwr.y + 1, 4, lwr.height - 2);
	g_assert_true(st->redraw_area_pending);
	g_assert_false(st->redraw_full_pending);
	assert_rect_eq(&st->redraw_area, &lwr);

	cover_w = (GdkRectangle){ (gint) (l.cover_x * lscale), (gint) (l.cover_y * lscale),
				  (gint) (l.cover_w * lscale), (gint) (l.cover_h * lscale) };
	index_w = (GdkRectangle){ cover_w.x, (gint) (l.index_y * lscale), cover_w.width,
				  (gint) (l.index_h * lscale) };
	g_assert_false(gdk_rectangle_intersect(&st->redraw_area, &cover_w, &sr));
	g_assert_false(gdk_rectangle_intersect(&st->redraw_area, &index_w, &sr));

	cvr_draw_work_reset();
	paint_scaled_to(out, st, ww, wh, lscale, phys);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().blit_ops, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().index_thumb_paints, ==, 0);

	cvr_window_redraw(st);
	paint_scaled_to(ref, st, ww, wh, lscale, phys);
	assert_surfaces_equal(out, ref, ww, wh);

	cairo_surface_destroy(out);
	cairo_surface_destroy(ref);
	dirty_state_free(st);
	dirty_fixture_free(f);
}

static void test_redraw_area_unskinned_partial(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	cairo_surface_t *out, *ref;
	CvrLayout l;
	GdkRectangle sr, wr, lr;
	const gint w = 360, h = 260;
	gint line_h, old_active, old_scroll;

	st->cfg.skinned = FALSE;
	cvr_lrc_free(st->lrc);
	st->lrc = lyrics_12();
	st->active_line = 2;
	st->lyrics_scroll = 0;
	cvr_layout_compute(st, w, h, &l);
	g_assert_cmpint(l.lyrics_w, >, 40);

	out = target_surface_new(w, h);
	ref = target_surface_new(w, h);
	cvr_window_redraw(st);
	paint_plain_to(out, st, w, h);

	cairo_surface_destroy(out);
	out = target_surface_new(w, h);
	cvr_stub_set_title("Unskinned title dirty redraw check text 987654");
	st->title_scroll = 7;
	g_assert_true(cvr_title_dirty_rect(&l, w, &sr));
	cvr_dirty_rect_to_widget(&sr, 1.0, &wr);
	cvr_window_redraw_area(st, wr.x, wr.y, wr.width, wr.height);
	assert_rect_eq(&st->redraw_area, &wr);

	cvr_draw_work_reset();
	paint_plain_to(out, st, w, h);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().index_thumb_paints, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().blit_ops, <=, 1);
	if (cvr_draw_work_get().blit_ops == 1)
		g_assert_cmpint(cvr_draw_work_get().last_blit_w, ==, 16);

	cvr_window_redraw(st);
	paint_plain_to(ref, st, w, h);
	assert_surfaces_equal(out, ref, w, h);

	cairo_surface_destroy(out);
	out = target_surface_new(w, h);
	old_active = st->active_line;
	old_scroll = st->lyrics_scroll;
	st->active_line = 5;
	line_h = cvr_lyric_line_height(st->cfg.font);
	g_assert_true(cvr_lyric_change_dirty_rect(st, &l, w, FALSE, old_active,
						  old_scroll, line_h, &lr));
	cvr_dirty_rect_to_widget(&lr, 1.0, &wr);
	cvr_window_redraw_area(st, wr.x, wr.y, wr.width, wr.height);
	assert_rect_eq(&st->redraw_area, &wr);

	cvr_draw_work_reset();
	paint_plain_to(out, st, w, h);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().blit_ops, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().index_thumb_paints, ==, 0);

	cvr_window_redraw(st);
	paint_plain_to(ref, st, w, h);
	assert_surfaces_equal(out, ref, w, h);

	cairo_surface_destroy(out);
	cairo_surface_destroy(ref);
	dirty_state_free(st);
	dirty_fixture_free(f);
}

void cvr_add_redraw_area_tests(void)
{
	g_test_add_func("/coverviewerxp/dirty-redraw-area-scaled-partial", test_redraw_area_scaled_partial);
	g_test_add_func("/coverviewerxp/dirty-redraw-area-unskinned-partial", test_redraw_area_unskinned_partial);
}
