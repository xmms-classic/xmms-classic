/* Production dirty-area redraw backing tests for CoverViewerXP.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <glib.h>
#include <glib/gstdio.h>
#include <cairo.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <string.h>

#include "General/coverviewerxp/cvr_cache.h"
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
#include "cvr_test_paint.h"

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

	cvr_test_paint_unscaled(st, cr, w, h);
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
	g_assert_true(cvr_lyric_change_dirty_rect(st, &l, sw, old_active,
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

static void save_solid_image(const gchar *path, guint32 rgba, gint width,
			     gint height)
{
	GdkPixbuf *pix = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, width, height);
	GError *error = NULL;

	g_assert_nonnull(pix);
	gdk_pixbuf_fill(pix, rgba);
	g_assert_true(gdk_pixbuf_save(pix, path, "png", &error, NULL));
	g_assert_no_error(error);
	g_object_unref(pix);
}

static guint32 pixbuf_rgba(GdkPixbuf *pix)
{
	const guchar *data = gdk_pixbuf_get_pixels(pix);
	gint channels = gdk_pixbuf_get_n_channels(pix);

	return ((guint32) data[0] << 24) | ((guint32) data[1] << 16) |
	       ((guint32) data[2] << 8) |
	       (channels >= 4 ? data[3] : 0xff);
}

static void test_thumbnail_large_bounded(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	gchar *large = g_build_filename(f->root, "large-cover.png", NULL);
	GdkPixbuf *small, *manager;
	CvrDrawWork work;
	guint cache_count;

	save_solid_image(large, 0xff3366ffu, 2400, 1600);
	cvr_draw_work_reset();
	small = cvr_cache_thumb(st, large, 30, 28);
	g_assert_nonnull(small);
	g_assert_cmpint(gdk_pixbuf_get_width(small), ==, 30);
	g_assert_cmpint(gdk_pixbuf_get_height(small), ==, 28);
	g_assert_cmpuint(pixbuf_rgba(small), ==, 0xff3366ffu);
	work = cvr_draw_work_get();
	g_assert_cmpuint(work.scale_ops, ==, 1);
	g_assert_cmpint(work.last_scale_src_w, >, 0);
	g_assert_cmpint(work.last_scale_src_w, <=, CVR_THUMB_SOURCE_EDGE);
	g_assert_cmpint(work.last_scale_src_h, <=, CVR_THUMB_SOURCE_EDGE);
	cache_count = g_hash_table_size(st->thumb_source_cache);
	g_assert_cmpuint(cache_count, ==, 1);

	cvr_draw_work_reset();
	g_assert_true(cvr_cache_thumb(st, large, 30, 28) == small);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);

	cvr_draw_work_reset();
	manager = cvr_cache_thumb(st, large, 48, 48);
	g_assert_nonnull(manager);
	g_assert_cmpint(gdk_pixbuf_get_width(manager), ==, 48);
	g_assert_cmpint(gdk_pixbuf_get_height(manager), ==, 48);
	g_assert_cmpuint(pixbuf_rgba(manager), ==, 0xff3366ffu);
	work = cvr_draw_work_get();
	g_assert_cmpuint(work.scale_ops, ==, 1);
	g_assert_cmpint(work.last_scale_src_w, <=, CVR_THUMB_SOURCE_EDGE);
	g_assert_cmpint(work.last_scale_src_h, <=, CVR_THUMB_SOURCE_EDGE);
	cache_count = g_hash_table_size(st->thumb_source_cache);
	g_assert_cmpuint(cache_count, ==, 1);
	cache_count = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(cache_count, ==, 2);

	cvr_draw_work_reset();
	g_assert_true(cvr_cache_thumb(st, large, 48, 48) == manager);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	cvr_thumb_cache_invalidate(st);
	g_assert_null(st->thumb_cache);
	g_assert_null(st->thumb_source_cache);
	g_free(large);
	dirty_state_free(st);
	dirty_fixture_free(f);
}

static void test_thumbnail_failure_cache_bounded(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	gchar *probe = g_build_filename(f->root, "probe-thumb.png", NULL);
	gboolean ok;
	guint i, cache_count;

	for (i = 0; i < 70; i++)
	{
		gchar *name = g_strdup_printf("broken-thumb-%02u.png", i);
		gchar *path = g_build_filename(f->root, name, NULL);

		g_free(name);
		ok = g_file_set_contents(path, "not-an-image", -1, NULL);
		g_assert_true(ok);
		g_assert_null(cvr_cache_thumb(st, path, 30, 28));
		g_assert_null(cvr_cache_thumb(st, path, 48, 48));
		cache_count = g_hash_table_size(st->thumb_cache);
		g_assert_cmpuint(cache_count, <=, CVR_THUMB_CACHE_MAX);
		g_free(path);
	}
	ok = g_file_set_contents(probe, "garbage", -1, NULL);
	g_assert_true(ok);
	g_assert_null(cvr_cache_thumb(st, probe, 30, 28));
	save_solid_image(probe, 0xff3366ffu, 64, 64);
	g_assert_null(cvr_cache_thumb(st, probe, 30, 28));
	cvr_thumb_cache_invalidate(st);
	GdkPixbuf *thumb = cvr_cache_thumb(st, probe, 30, 28);

	g_assert_nonnull(thumb);
	g_assert_cmpuint(pixbuf_rgba(thumb), ==, 0xff3366ffu);
	cache_count = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(cache_count, ==, 1);
	g_free(probe);
	dirty_state_free(st);
	dirty_fixture_free(f);
}

static void test_paint_remap_retains_backing(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	cairo_surface_t *out, *ref;
	CvrLayout l;
	gdouble lscale, phys;
	guint cache_size, cache_now;
	gint ww = 600, wh = 460, sw, sh;

	cfg.doublesize = 1;
	lscale = cvr_window_lscale(st);
	phys = cvr_window_skin_scale(st);
	cvr_draw_work_set_widget_size(ww, wh);
	cvr_skin_size_from_widget(ww, wh, lscale, &sw, &sh);
	cvr_layout_compute(st, sw, sh, &l);
	out = target_surface_new(ww, wh);
	ref = target_surface_new(ww, wh);
	cvr_window_redraw(st);
	paint_scaled_to(out, st, ww, wh, lscale, phys);
	g_assert_true(st->paint_backing_valid);
	cache_size = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(cache_size, >, 0);

	cairo_surface_destroy(out);
	out = target_surface_new(ww, wh);
	cvr_draw_work_reset();
	paint_scaled_to(out, st, ww, wh, lscale, phys);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	cache_now = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(cache_now, ==, cache_size);
	cvr_window_redraw(st);
	paint_scaled_to(ref, st, ww, wh, lscale, phys);
	assert_surfaces_equal(out, ref, ww, wh);

	st->title_scroll = 7;
	cvr_queue_title_redraw(st);
	g_assert_true(st->redraw_area_pending);
	cvr_draw_work_reset();
	paint_scaled_to(out, st, ww, wh, lscale, phys);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().index_thumb_paints, ==, 0);
	cairo_surface_destroy(ref);
	ref = target_surface_new(ww, wh);
	cvr_window_redraw(st);
	paint_scaled_to(ref, st, ww, wh, lscale, phys);
	assert_surfaces_equal(out, ref, ww, wh);

	cairo_surface_destroy(out);
	out = target_surface_new(ww, wh);
	cvr_draw_work_reset();
	paint_scaled_to(out, st, ww, wh, lscale, phys);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	assert_surfaces_equal(out, ref, ww, wh);
	cache_now = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(cache_now, ==, cache_size);
	cairo_surface_destroy(out);
	cairo_surface_destroy(ref);
	dirty_state_free(st);
	dirty_fixture_free(f);
}

void cvr_add_redraw_area_tests(void)
{
	g_test_add_func("/coverviewerxp/dirty-redraw-area-scaled-partial", test_redraw_area_scaled_partial);
	g_test_add_func("/coverviewerxp/thumbnail-cache-large-bounded",
			test_thumbnail_large_bounded);
	g_test_add_func("/coverviewerxp/thumbnail-cache-failure-bound",
			test_thumbnail_failure_cache_bounded);
	g_test_add_func("/coverviewerxp/paint-remap-retains-backing",
			test_paint_remap_retains_backing);
}
