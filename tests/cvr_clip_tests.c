/* Clip-aware paint skipping and pixel parity tests for CoverViewerXP.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <glib.h>
#include <string.h>
#include <cairo.h>
#include <gdk-pixbuf/gdk-pixbuf.h>

#include "General/coverviewerxp/cvr_cache.h"
#include "General/coverviewerxp/cvr_dirty.h"
#include "General/coverviewerxp/cvr_draw.h"
#include "General/coverviewerxp/cvr_scale.h"
#include "General/coverviewerxp/cvr_title.h"
#include "General/coverviewerxp/cvr_ui.h"
#include "cvr_dirty_fixture.h"
#include "cvr_test_paint.h"
#include "cvr_draw_work.h"
#include "cvr_stub_skin.h"

static cairo_surface_t *surface_new(gint w, gint h, guint32 bg)
{
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
	cairo_t *cr = cairo_create(s);

	cairo_set_source_rgba(cr, ((bg >> 16) & 0xff) / 255.0, ((bg >> 8) & 0xff) / 255.0,
			      (bg & 0xff) / 255.0, ((bg >> 24) & 0xff) / 255.0);
	cairo_paint(cr);
	cairo_destroy(cr);
	cairo_surface_flush(s);
	return s;
}

static guint32 pixel_at(cairo_surface_t *s, gint x, gint y)
{
	gint stride = cairo_image_surface_get_stride(s);
	const guint8 *data = cairo_image_surface_get_data(s);

	return ((const guint32 *) (data + y * stride))[x];
}

static guint lyric_text_draws(gint *first_y)
{
	guint i, n = 0, count = cvr_draw_work_get().text_draws;

	for (i = 0; i < count; i++)
	{
		const CvrDrawText *t = cvr_draw_work_text(i);

		if (t->text && g_str_has_prefix(t->text, "Lyric"))
		{
			if (!n && first_y)
				*first_y = t->y;
			n++;
		}
	}
	return n;
}

static gboolean text_drawn(const gchar *text)
{
	guint i, count = cvr_draw_work_get().text_draws;

	for (i = 0; i < count; i++)
		if (g_strcmp0(cvr_draw_work_text(i)->text, text) == 0)
			return TRUE;
	return FALSE;
}

static void paint_full_warm(cairo_surface_t *s, CvrState *st, gint w, gint h)
{
	cairo_t *cr = cairo_create(s);

	cvr_test_paint_unscaled(st, cr, w, h);
	cairo_destroy(cr);
	cairo_surface_flush(s);
}

static void test_clip_title_skips_cover_and_index(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	cairo_surface_t *warm = surface_new(300, 300, 0xff123456u);
	CvrLayout l;
	GdkRectangle tr, clip;
	cairo_t *cr;

	st->lrc = cvr_lrc_parse("[00:01.00]Lyric zero\n[00:02.00]Lyric one\n");
	st->active_line = 1;
	cvr_layout_compute(st, 300, 300, &l);
	paint_full_warm(warm, st, 300, 300);
	g_assert_cmpuint(st->covers->paths->len, ==, 3);
	g_assert_true(cvr_title_dirty_rect(&l, 300, &tr));
	clip = (GdkRectangle){ tr.x, tr.y, tr.width - 40, tr.height };

	g_clear_object(&st->scaled_cover);
	st->scaled_w = st->scaled_h = 0;
	cairo_surface_destroy(warm);
	warm = surface_new(300, 300, 0xff123456u);
	cr = cairo_create(warm);
	cairo_rectangle(cr, clip.x, clip.y, clip.width, clip.height);
	cairo_clip(cr);
	cvr_draw_work_reset();
	cvr_test_paint_unscaled(st, cr, 300, 300);
	cairo_destroy(cr);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().blit_ops, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().index_thumb_paints, ==, 0);
	g_assert_cmpuint(lyric_text_draws(NULL), ==, 0);
	g_assert_false(text_drawn("No cover"));

	cvr_draw_work_reset();
	cr = cairo_create(warm);
	cairo_rectangle(cr, clip.x, clip.y, clip.width, clip.height);
	cairo_clip(cr);
	cvr_draw_paint_interior(st, cr, 300, 300, 1.0);
	cairo_destroy(cr);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().blit_ops, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().index_thumb_paints, ==, 0);

	cairo_surface_destroy(warm);
	cvr_lrc_free(st->lrc);
	st->lrc = NULL;
	dirty_state_free(st);
	dirty_fixture_free(f);
}

static void test_clip_lyric_row_skips_other_lines_and_index(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	cairo_surface_t *warm, *partial;
	CvrLayout l;
	GdkRectangle rr;
	cairo_t *cr;
	gint line_h, first_y = 0, expected_y;

	cvr_lrc_free(st->lrc);
	st->lrc = cvr_lrc_parse("[00:00.00]Lyric line 0\n[00:01.00]Lyric line 1\n"
				"[00:02.00]Lyric line 2\n[00:03.00]Lyric line 3\n"
				"[00:04.00]Lyric line 4\n[00:05.00]Lyric line 5\n"
				"[00:06.00]Lyric line 6\n[00:07.00]Lyric line 7\n"
				"[00:08.00]Lyric line 8\n[00:09.00]Lyric line 9\n");
	st->cfg.show_title = TRUE;
	st->cfg.show_index = TRUE;
	st->active_line = 4;
	st->lyrics_scroll = 0;
	cvr_stub_set_title("TITLE_SENTINEL");
	cvr_layout_compute(st, 400, 320, &l);
	g_assert_cmpint(l.lyrics_w, >, 40);
	warm = surface_new(400, 320, 0xff123456u);
	paint_full_warm(warm, st, 400, 320);

	line_h = cvr_lyric_line_height(st->cfg.font);
	g_assert_true(cvr_lyric_row_rect(&l, 10, 0, 4, line_h, &rr));
	expected_y = l.body_y + 4 + 4 * line_h;
	g_clear_object(&st->scaled_cover);
	st->scaled_w = st->scaled_h = 0;

	partial = surface_new(400, 320, 0xff123456u);
	cr = cairo_create(partial);
	cairo_rectangle(cr, rr.x, rr.y, rr.width - 10, rr.height);
	cairo_clip(cr);
	cvr_draw_work_reset();
	cvr_stub_skin_clear_draws();
	cvr_test_paint_unscaled(st, cr, 400, 320);
	cairo_destroy(cr);

	g_assert_cmpuint(lyric_text_draws(&first_y), ==, 1);
	g_assert_cmpint(first_y, ==, expected_y);
	g_assert_true(text_drawn("Lyric line 4"));
	g_assert_false(text_drawn("Lyric line 3"));
	g_assert_false(text_drawn("Lyric line 5"));
	g_assert_false(text_drawn("TITLE_SENTINEL"));
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().blit_ops, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().index_thumb_paints, ==, 0);
	g_assert_cmpuint(cvr_stub_draw_count(), ==, 0);

	cairo_surface_flush(partial);
	cairo_surface_flush(warm);
	for (guint y = 0; y < 320; y++)
		for (guint x = 0; x < 400; x++)
			if (x < (guint) rr.x - 2 || x > (guint) (rr.x + rr.width - 10) + 2 ||
			    y < (guint) rr.y - 2 || y > (guint) (rr.y + rr.height) + 2)
				g_assert_cmphex(pixel_at(partial, x, y), ==, 0xff123456u);

	{
		guint x0 = (guint) (rr.x + 3), x1 = (guint) (rr.x + rr.width - 14);
		guint y0 = (guint) (rr.y + 2), y1 = (guint) (rr.y + rr.height - 2);
		guint x, y;

		for (y = y0; y < y1; y++)
			for (x = x0; x < x1; x++)
				g_assert_cmphex(pixel_at(partial, x, y), ==, pixel_at(warm, x, y));
	}

	cairo_surface_destroy(partial);
	cairo_surface_destroy(warm);
	dirty_state_free(st);
	dirty_fixture_free(f);
}

static void test_clip_scaled_paint_skips_and_matches_full(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	cairo_surface_t *full, *part;
	CvrLayout l;
	GdkRectangle rr, dr;
	cairo_t *cr;
	gint line_h, first_y = 0;
	gdouble lscale = 2.0, phys = 2.0;

	cvr_lrc_free(st->lrc);
	st->lrc = cvr_lrc_parse("[00:00.00]Lyric a\n[00:01.00]Lyric b\n"
				"[00:02.00]Lyric c\n[00:03.00]Lyric d\n"
				"[00:04.00]Lyric e\n[00:05.00]Lyric f\n");
	st->active_line = 2;
	st->cfg.show_index = TRUE;
	cvr_layout_compute(st, 300, 300, &l);
	full = surface_new(600, 600, 0xff123456u);
	cr = cairo_create(full);
	cvr_draw_paint_scaled(st, cr, 600, 600, lscale, phys);
	cairo_destroy(cr);
	cairo_surface_flush(full);

	line_h = cvr_lyric_line_height(st->cfg.font);
	g_assert_true(cvr_lyric_row_rect(&l, 6, 0, 2, line_h, &rr));
	g_clear_object(&st->scaled_cover);
	st->scaled_w = st->scaled_h = 0;
	dr = (GdkRectangle){ (gint) (rr.x * lscale), (gint) (rr.y * lscale),
			     (gint) ((rr.width - 10) * lscale), (gint) (rr.height * lscale) };
	part = surface_new(600, 600, 0xff123456u);
	cr = cairo_create(part);
	cairo_rectangle(cr, dr.x, dr.y, dr.width, dr.height);
	cairo_clip(cr);
	cvr_draw_work_reset();
	cvr_draw_paint_scaled(st, cr, 600, 600, lscale, phys);
	cairo_destroy(cr);

	g_assert_cmpuint(lyric_text_draws(&first_y), ==, 1);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().blit_ops, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().index_thumb_paints, ==, 0);

	cairo_surface_flush(part);
	for (gint y = dr.y + 4; y < dr.y + dr.height - 4; y++)
		for (gint x = dr.x + 4; x < dr.x + dr.width - 4; x++)
			g_assert_cmphex(pixel_at(part, x, y), ==, pixel_at(full, x, y));
	for (gint y = 0; y < 600; y += 3)
		for (gint x = 0; x < 600; x += 3)
			if (x < dr.x - 3 || x > dr.x + dr.width + 3 ||
			    y < dr.y - 3 || y > dr.y + dr.height + 3)
				g_assert_cmphex(pixel_at(part, x, y), ==, 0xff123456u);

	cairo_surface_destroy(part);
	cairo_surface_destroy(full);
	dirty_state_free(st);
	dirty_fixture_free(f);
}

static void test_full_clip_output_unchanged(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	cairo_surface_t *plain = surface_new(400, 320, 0x00000000u), *clipped = surface_new(400, 320, 0x00000000u);
	cairo_t *cr;
	CvrLayout l;

	st->lrc = cvr_lrc_parse("[00:00.00]Lyric A\n[00:01.00]Lyric B\n");
	st->active_line = 1;
	cvr_layout_compute(st, 400, 320, &l);
	cr = cairo_create(plain);
	cvr_test_paint_unscaled(st, cr, 400, 320);
	cairo_destroy(cr);
	cr = cairo_create(clipped);
	cairo_rectangle(cr, 0, 0, 400, 320);
	cairo_clip(cr);
	cvr_test_paint_unscaled(st, cr, 400, 320);
	cairo_destroy(cr);
	cairo_surface_flush(plain);
	cairo_surface_flush(clipped);
	g_assert_cmpint(cairo_image_surface_get_stride(plain), ==, cairo_image_surface_get_stride(clipped));
	g_assert_true(memcmp(cairo_image_surface_get_data(plain), cairo_image_surface_get_data(clipped),
			     (gsize) cairo_image_surface_get_stride(plain) * 320) == 0);

	cairo_surface_destroy(plain);
	cairo_surface_destroy(clipped);
	cvr_lrc_free(st->lrc);
	st->lrc = NULL;
	dirty_state_free(st);
	dirty_fixture_free(f);
}

static guint32 rgba_to_cairo(guint32 rgba)
{
	return ((rgba & 0xffu) << 24) | (((rgba >> 24) & 0xffu) << 16) |
	       (((rgba >> 16) & 0xffu) << 8) | ((rgba >> 8) & 0xffu);
}

static guint32 extra_cover_rgba(guint i)
{
	guint32 r = (i * 19 + 17) & 0xff;
	guint32 g = (i * 37 + 5) & 0xff;
	guint32 b = (i * 53 + 11) & 0xff;

	return (r << 24) | (g << 16) | (b << 8) | 0xffu;
}

static guint32 path_expected_color(const gchar *path)
{
	const gchar *base = strrchr(path, '/');

	base = base ? base + 1 : path;
	if (base[0] == 'c' && base[1] >= '0' && base[1] <= '2' &&
	    base[2] == '.')
		return rgba_to_cairo(0xff8040ffu +
				    (((guint32) (base[1] - '0')) << 8));
	if (base[0] == 'x' && g_ascii_isdigit(base[1]) &&
	    g_ascii_isdigit(base[2]))
	{
		guint i = (guint) (base[1] - '0') * 10 + (guint) (base[2] - '0');

		if (i < 13)
			return rgba_to_cairo(extra_cover_rgba(i));
	}
	return 0;
}

static void save_solid_rgba(const gchar *path, guint32 rgba, gint size)
{
	GdkPixbuf *pix = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, size, size);

	g_assert_nonnull(pix);
	gdk_pixbuf_fill(pix, rgba);
	g_assert_true(gdk_pixbuf_save(pix, path, "png", NULL, NULL));
	g_object_unref(pix);
}

static void test_thumbnail_rapid_selection_remap(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	cairo_surface_t *out;
	CvrLayout l;
	guint i, cache_count;

	for (i = 0; i < 13; i++)
	{
		gchar *name = g_strdup_printf("x%02u.png", i);
		gchar *path = g_build_filename(f->album, name, NULL);

		g_free(name);
		save_solid_rgba(path, extra_cover_rgba(i), 64);
		g_free(path);
	}
	cvr_window_refresh_covers(st);
	cvr_load_wait(st);
	g_assert_cmpuint(st->covers->paths->len, ==, 16);
	cvr_draw_work_set_widget_size(300, 230);
	out = surface_new(300, 230, 0xff000000u);
	cvr_window_redraw(st);
	paint_full_warm(out, st, 300, 230);
	cvr_layout_compute(st, 300, 230, &l);
	g_assert_cmpuint(l.index_count, >, 1);
	g_assert_cmpuint(l.index_count, <, 16);
	cache_count = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(cache_count, ==, l.index_count);

	for (gint pass = 0; pass < 2; pass++)
		for (guint idx = 0; idx < 16; idx++)
		{
			cvr_window_set_cover(st, idx);
			cvr_load_wait(st);
			cvr_draw_work_reset();
			paint_full_warm(out, st, 300, 230);
			cvr_layout_compute(st, 300, 230, &l);
			g_assert_cmpuint(l.index_start + l.index_count, <=, 16);
			for (guint cell = 0; cell < l.index_count; cell++)
			{
				const gchar *path = g_ptr_array_index(
					st->covers->paths, l.index_start + cell);
				guint32 expect = path_expected_color(path);

				g_assert_cmpuint(expect, !=, 0);
				g_assert_cmphex(pixel_at(out,
					l.index_rects[cell].x + 12,
					l.index_rects[cell].y + 12), ==, expect);
			}
			if (pass == 1)
			{
				g_assert_cmpuint(cvr_draw_work_get().image_loads, ==, 0);
				g_assert_cmpuint(cvr_draw_work_get().scale_ops, <=, 1);
			}
		}
	cache_count = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(cache_count, ==, 16);
	for (i = 0; i < 48; i++)
		cvr_window_set_cover(st, (i * 5) % 16);
	cvr_load_wait(st);
	g_assert_cmpuint(st->cover_index, ==, (47 * 5) % 16);
	cvr_draw_work_reset();
	paint_full_warm(out, st, 300, 230);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, <=, 1);
	cache_count = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(cache_count, ==, 16);
	cvr_window_set_cover(st, st->cover_index);
	cvr_load_wait(st);
	cvr_draw_work_reset();
	paint_full_warm(out, st, 300, 230);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, <=, 1);
	cache_count = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(cache_count, ==, 16);
	cairo_surface_destroy(out);
	dirty_state_free(st);
	dirty_fixture_free(f);
}

void cvr_add_clip_tests(void)
{
	g_test_add_func("/coverviewerxp/dirty-clip-title-skips-cover-index", test_clip_title_skips_cover_and_index);
	g_test_add_func("/coverviewerxp/dirty-clip-lyric-row-skips-lines", test_clip_lyric_row_skips_other_lines_and_index);
	g_test_add_func("/coverviewerxp/dirty-clip-scaled-skips-and-matches", test_clip_scaled_paint_skips_and_matches_full);
	g_test_add_func("/coverviewerxp/dirty-full-clip-pixel-parity", test_full_clip_output_unchanged);
	g_test_add_func("/coverviewerxp/thumbnail-cache-rapid-remap",
			test_thumbnail_rapid_selection_remap);
}
