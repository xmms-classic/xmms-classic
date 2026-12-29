/* Resize release settle and pre-reduced shrink source tests for CoverViewerXP.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <glib.h>
#include <cairo.h>
#include <gdk-pixbuf/gdk-pixbuf.h>

#include "General/coverviewerxp/cvr_cache.h"
#include "General/coverviewerxp/cvr_dirty.h"
#include "General/coverviewerxp/cvr_draw.h"
#include "General/coverviewerxp/cvr_resize.h"
#include "General/coverviewerxp/cvr_scale.h"
#include "General/coverviewerxp/cvr_ui.h"
#include "xmms/widget.h"
#include "xmms/skinnedwin.h"
#include "xmms/vis.h"
#include "xmms/main.h"
#include "cvr_dirty_fixture.h"
#include "cvr_draw_work.h"
#include "cvr_stub_skin.h"

static gchar *old_user_dir;

void cvr_resize_test_counters_reset(gboolean intercept);
void cvr_resize_test_counts(guint *applied, guint *saved);

static CvrState *settle_state_new(gint start_w, gint start_h)
{
	gchar *tmp = g_dir_make_tmp("cvr-settle-XXXXXX", NULL);
	CvrState *st;

	g_assert_nonnull(tmp);
	old_user_dir = g_strdup(g_getenv("XMMS_USER_DIR"));
	g_setenv("XMMS_USER_DIR", tmp, TRUE);
	g_free(tmp);
	cvr_stub_skin_set(FALSE);
	cfg.doublesize = 0;
	st = cvr_state_new();
	st->cfg.preserve_ratio = TRUE;
	st->cfg.show_title = FALSE;
	st->cfg.show_buttons = FALSE;
	st->cfg.show_index = FALSE;
	st->cfg.lyrics_enabled = FALSE;
	st->cfg.slideshow = FALSE;
	st->cfg.window_width = start_w;
	st->cfg.window_height = start_h;
	st->cover_pixbuf = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, 3000, 3000);
	g_assert_nonnull(st->cover_pixbuf);
	gdk_pixbuf_fill(st->cover_pixbuf, 0xff4080ffu);
	st->area = (GtkWidget *) st;
	cvr_resize_test_counters_reset(TRUE);
	return st;
}

static void settle_state_free(CvrState *st)
{
	cvr_resize_test_counters_reset(FALSE);
	cvr_draw_work_set_orig_source(NULL);
	cvr_draw_work_set_widget_size(0, 0);
	st->area = NULL;
	st->window = NULL;
	cvr_state_free(st);
	cvr_stub_skin_set(FALSE);
	if (old_user_dir)
		g_setenv("XMMS_USER_DIR", old_user_dir, TRUE);
	else
		g_unsetenv("XMMS_USER_DIR");
	g_clear_pointer(&old_user_dir, g_free);
}

static void paint_direct(CvrState *st, gint w, gint h)
{
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1200, 1100);
	cairo_t *cr = cairo_create(s);

	cvr_draw_paint_interior(st, cr, w, h, 1.0);
	g_assert_cmpint(cairo_status(cr), ==, CAIRO_STATUS_SUCCESS);
	cairo_destroy(cr);
	cairo_surface_destroy(s);
}

static void test_release_target_ignores_stale_alloc(void)
{
	const gint start_w = 400, start_h = 320, end_w = 580, end_h = 460;
	CvrState *st = settle_state_new(start_w, start_h);
	gint pw, ph, end_pw, end_ph;

	cvr_draw_work_set_widget_size(start_w, start_h);
	paint_direct(st, start_w, start_h);
	g_assert_nonnull(st->scaled_cover);

	cvr_resize_begin(st, start_w, start_h, 100.0, 100.0);
	g_assert_true(st->resizing);

	cvr_draw_work_set_widget_size(start_w, start_h);
	cvr_draw_work_reset();
	cvr_resize_release(st, 100.0 + (end_w - start_w), 100.0 + (end_h - start_h));

	g_assert_cmpint(st->cfg.window_width, ==, end_w);
	g_assert_cmpint(st->cfg.window_height, ==, end_h);
	g_assert_false(cvr_resize_is_active(st));
	g_assert_cmpuint(st->settle_source_id, ==, 0);
	cvr_cover_physical_size(st, end_w, end_h, 1.0, &pw, &ph);
	g_assert_nonnull(st->scaled_cover);
	g_assert_cmpint(st->scaled_w, ==, pw);
	g_assert_cmpint(st->scaled_h, ==, ph);
	g_assert_cmpint(gdk_pixbuf_get_width(st->scaled_cover), ==, pw);
	g_assert_cmpint(gdk_pixbuf_get_height(st->scaled_cover), ==, ph);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 1);

	cvr_draw_work_set_widget_size(end_w, end_h);
	cvr_draw_work_reset();
	cvr_resize_size_changed(st);
	g_assert_cmpuint(st->settle_source_id, ==, 0);
	g_assert_false(cvr_resize_is_active(st));
	cvr_resize_area_resized(st, end_w, end_h);
	g_assert_cmpuint(st->settle_source_id, ==, 0);
	paint_direct(st, end_w, end_h);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);

	cvr_draw_work_set_widget_size(620, 490);
	cvr_resize_area_resized(st, 620, 490);
	g_assert_cmpint(st->cfg.window_width, ==, 620);
	g_assert_cmpint(st->cfg.window_height, ==, 490);
	g_assert_cmpuint(st->settle_source_id, !=, 0);
	g_assert_true(cvr_resize_is_active(st));
	cvr_draw_work_reset();
	g_assert_cmpint(cvr_resize_settle_timeout(st), ==, G_SOURCE_REMOVE);
	g_assert_cmpuint(st->settle_source_id, ==, 0);
	g_assert_false(cvr_resize_is_active(st));
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 1);
	g_assert_cmpint(cvr_draw_work_get().last_scale_src_w, ==, 3000);
	g_assert_cmpint(cvr_draw_work_get().last_scale_interp, ==, GDK_INTERP_BILINEAR);
	cvr_cover_physical_size(st, 620, 490, 1.0, &end_pw, &end_ph);
	g_assert_cmpint(st->scaled_w, ==, end_pw);
	g_assert_cmpint(st->scaled_h, ==, end_ph);
	cvr_draw_work_reset();
	paint_direct(st, 620, 490);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	cvr_resize_cancel(st);
	settle_state_free(st);
}

static void test_prereduced_shrink_scales_from_cache(void)
{
	static const gint shrink[][2] = {
		{ 400, 320 }, { 300, 240 }, { 220, 176 },
		{ 160, 128 }, { 110, 88 }, { 80, 64 },
	};
	CvrState *st = settle_state_new(300, 240);
	gint pw, ph;

	cvr_draw_work_set_orig_source(st->cover_pixbuf);
	cvr_resize_intermediate_pixbuf(st, 200, 200);
	g_assert_nonnull(st->prereduced_cover);

	cvr_resize_intermediate_pixbuf(st, 350, 280);
	cvr_resize_intermediate_pixbuf(st, 600, 480);
	g_assert_nonnull(st->prereduced_cover);
	pw = 600;
	ph = 480;
	g_assert_cmpint(gdk_pixbuf_get_width(st->prereduced_cover), <=, 2 * pw);
	g_assert_cmpint(gdk_pixbuf_get_height(st->prereduced_cover), <=, 2 * ph);

	cvr_draw_work_reset();
	for (guint i = 0; i < G_N_ELEMENTS(shrink); i++)
	{
		pw = shrink[i][0];
		ph = shrink[i][1];
		cvr_draw_work_reset();
		g_assert_true(cvr_resize_intermediate_pixbuf(st, pw, ph) != NULL);
		gint rw = gdk_pixbuf_get_width(st->prereduced_cover);
		gint rh = gdk_pixbuf_get_height(st->prereduced_cover);

		g_assert_cmpint(rw, >=, pw);
		g_assert_cmpint(rh, >=, ph);
		g_assert_cmpint(rw, <=, 2 * pw);
		g_assert_cmpint(rh, <=, 2 * ph);
		g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 1);
		g_assert_cmpuint(cvr_draw_work_get().orig_scale_ops, ==, 0);
		g_assert_cmpint(cvr_draw_work_get().last_scale_src_w, <, 3000);
		g_assert_true(st->prereduced_origin == st->cover_pixbuf);
	}
	settle_state_free(st);
}

static void test_area_resize_lag_during_drag(void)
{
	const gint start_w = 400, start_h = 320, end_w = 575, end_h = 460;
	CvrState *st = settle_state_new(start_w, start_h);
	guint first_timer;

	cvr_draw_work_set_widget_size(start_w, start_h);
	cvr_resize_begin(st, start_w, start_h, 100.0, 100.0);
	cvr_resize_motion(st, 100.0 + (end_w - start_w), 100.0 + (end_h - start_h));
	g_assert_cmpint(st->cfg.window_width, ==, end_w);
	g_assert_cmpint(st->cfg.window_height, ==, end_h);

	cvr_resize_area_resized(st, start_w + 25, start_h + 29);
	g_assert_cmpint(st->cfg.window_width, ==, end_w);
	g_assert_cmpint(st->cfg.window_height, ==, end_h);
	g_assert_cmpuint(st->settle_source_id, ==, 0);

	cvr_resize_release(st, 100.0 + (end_w - start_w), 100.0 + (end_h - start_h));
	g_assert_cmpint(st->cfg.window_width, ==, end_w);
	g_assert_cmpint(st->cfg.window_height, ==, end_h);
	g_assert_false(cvr_resize_is_active(st));
	cvr_resize_area_resized(st, end_w, end_h);
	g_assert_cmpuint(st->settle_source_id, ==, 0);

	cvr_resize_area_resized(st, 640, 500);
	g_assert_cmpint(st->cfg.window_width, ==, 640);
	g_assert_cmpint(st->cfg.window_height, ==, 500);
	g_assert_cmpuint(st->settle_source_id, !=, 0);
	first_timer = st->settle_source_id;
	g_assert_true(g_main_context_find_source_by_id(NULL, first_timer) != NULL);
	cvr_resize_area_resized(st, 640, 500);
	g_assert_cmpuint(st->settle_source_id, ==, first_timer);
	cvr_resize_area_resized(st, 680, 520);
	g_assert_cmpint(st->cfg.window_width, ==, 680);
	g_assert_cmpint(st->cfg.window_height, ==, 520);
	g_assert_cmpuint(st->settle_source_id, !=, 0);
	g_assert_cmpuint(st->settle_source_id, !=, first_timer);
	g_assert_null(g_main_context_find_source_by_id(NULL, first_timer));
	g_assert_nonnull(g_main_context_find_source_by_id(NULL, st->settle_source_id));

	settle_state_free(st);
}

static gboolean noop_timeout_cb(gpointer data)
{
	(void) data;
	return G_SOURCE_CONTINUE;
}

static void assert_counts(guint expect_applied, guint expect_saved)
{
	guint applied = 0, saved = 0;

	cvr_resize_test_counts(&applied, &saved);
	g_assert_cmpuint(applied, ==, expect_applied);
	g_assert_cmpuint(saved, ==, expect_saved);
}

static void test_resize_abort_saves_geometry_once(void)
{
	CvrState *st = settle_state_new(275, 230);
	guint sid;

	cvr_resize_begin(st, 275, 230, 100.0, 100.0);
	cvr_resize_abort(st);
	g_assert_false(st->resizing);
	assert_counts(0, 0);

	cvr_resize_begin(st, 275, 230, 100.0, 100.0);
	cvr_resize_motion(st, 150.0, 158.0);
	g_assert_cmpint(st->cfg.window_width, ==, 325);
	g_assert_cmpint(st->cfg.window_height, ==, 288);
	assert_counts(1, 0);

	st->settle_source_id = g_timeout_add(10000, noop_timeout_cb, NULL);
	sid = st->settle_source_id;
	g_assert_nonnull(g_main_context_find_source_by_id(NULL, sid));

	cvr_resize_abort(st);
	g_assert_false(st->resizing);
	g_assert_cmpuint(st->settle_source_id, ==, 0);
	g_assert_null(g_main_context_find_source_by_id(NULL, sid));
	g_assert_false(cvr_resize_is_active(st));
	assert_counts(1, 1);

	cvr_resize_abort(st);
	cvr_resize_cancel(st);
	cvr_resize_motion(st, 400.0, 400.0);
	g_assert_cmpint(st->cfg.window_width, ==, 325);
	g_assert_cmpint(st->cfg.window_height, ==, 288);
	assert_counts(1, 1);
	while (g_main_context_pending(NULL))
		g_main_context_iteration(NULL, FALSE);
	settle_state_free(st);
}

static void test_resize_endings_stop_motion_until_next_begin(void)
{
	CvrState *st = settle_state_new(300, 300);

	cvr_resize_begin(st, 300, 300, 100.0, 100.0);
	cvr_resize_motion(st, 140.0, 130.0);
	g_assert_cmpint(st->cfg.window_width, ==, 340);
	g_assert_cmpint(st->cfg.window_height, ==, 330);

	cvr_resize_abort(st);
	cvr_resize_motion(st, 220.0, 210.0);
	g_assert_cmpint(st->cfg.window_width, ==, 340);
	g_assert_cmpint(st->cfg.window_height, ==, 330);
	assert_counts(1, 1);

	cvr_resize_begin(st, 340, 330, 200.0, 200.0);
	g_assert_true(st->resizing);
	cvr_resize_motion(st, 250.0, 250.0);
	g_assert_cmpint(st->cfg.window_width, ==, 390);
	g_assert_cmpint(st->cfg.window_height, ==, 380);
	cvr_resize_cancel(st);
	cvr_resize_motion(st, 300.0, 300.0);
	g_assert_cmpint(st->cfg.window_width, ==, 390);
	g_assert_cmpint(st->cfg.window_height, ==, 380);
	assert_counts(2, 1);
	settle_state_free(st);
}

static void test_resize_non_grip_settle_debounce(void)
{
	CvrState *st = settle_state_new(400, 300);
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1200, 1100);
	cairo_t *cr = cairo_create(surface);
	gint crisp_w;

	cairo_surface_destroy(surface);
	guint id1, id2;

	cvr_draw_paint_interior(st, cr, 400, 300, 1.0);
	crisp_w = st->scaled_w;

	st->cfg.window_width = 440;
	st->cfg.window_height = 330;
	cvr_resize_size_changed(st);
	id1 = st->settle_source_id;
	g_assert_cmpuint(id1, !=, 0);
	g_assert_true(cvr_resize_is_active(st));

	cvr_draw_work_reset();
	cvr_draw_paint_interior(st, cr, 440, 330, 1.0);
	g_assert_cmpint(st->scaled_w, ==, crisp_w);
	g_assert_nonnull(st->prereduced_cover);
	g_assert_cmpuint(cvr_draw_work_get().image_loads, ==, 0);

	st->cfg.window_width = 480;
	st->cfg.window_height = 360;
	cvr_resize_size_changed(st);
	id2 = st->settle_source_id;
	g_assert_cmpuint(id2, !=, 0);
	g_assert_cmpuint(id2, !=, id1);
	g_assert_null(g_main_context_find_source_by_id(NULL, id1));
	g_assert_nonnull(g_main_context_find_source_by_id(NULL, id2));

	cvr_draw_work_reset();
	g_assert_cmpint(cvr_resize_settle_timeout(st), ==, G_SOURCE_REMOVE);
	g_assert_cmpuint(st->settle_source_id, ==, 0);
	g_assert_null(g_main_context_find_source_by_id(NULL, id2));
	g_assert_false(cvr_resize_is_active(st));
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 1);
	g_assert_cmpint(cvr_draw_work_get().last_scale_src_w, ==, 3000);
	g_assert_cmpint(cvr_draw_work_get().last_scale_interp, ==, GDK_INTERP_BILINEAR);

	cvr_draw_work_reset();
	cvr_draw_paint_interior(st, cr, 480, 360, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);

	cvr_resize_size_changed(st);
	g_assert_cmpuint(st->settle_source_id, ==, 0);

	cvr_resize_begin(st, 480, 360, 0.0, 0.0);
	st->cfg.window_width = 520;
	st->cfg.window_height = 390;
	cvr_resize_size_changed(st);
	g_assert_cmpuint(st->settle_source_id, ==, 0);
	cvr_resize_cancel(st);
	cairo_destroy(cr);
	settle_state_free(st);
}

static void paint_scaled_clipped(cairo_surface_t *surface, CvrState *st,
				 gint width, gint height)
{
	cairo_t *cr = cairo_create(surface);

	cairo_rectangle(cr, 0, 0, width, height);
	cairo_clip(cr);
	cvr_draw_paint_scaled(st, cr, width, height, 1.0, 1.0);
	g_assert_cmpint(cairo_status(cr), ==, CAIRO_STATUS_SUCCESS);
	cairo_destroy(cr);
	cairo_surface_flush(surface);
}

static void assert_surface_region_equal(cairo_surface_t *a,
					cairo_surface_t *b, gint width,
					gint height)
{
	const guint8 *pa = cairo_image_surface_get_data(a);
	const guint8 *pb = cairo_image_surface_get_data(b);
	gint sa = cairo_image_surface_get_stride(a);
	gint sb = cairo_image_surface_get_stride(b);

	for (gint y = 0; y < height; y++)
		for (gint x = 0; x < width; x++)
			g_assert_cmphex(((const guint32 *) (pa + y * sa))[x],
					==,
					((const guint32 *) (pb + y * sb))[x]);
}

static void test_resize_churn_preserves_thumbs_and_settle(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	const gint start_w = 300, start_h = 230;
	gint pw, ph, end_w, end_h;
	guint cache_size, cache_now;
	cairo_surface_t *out, *ref;
	CvrDrawWork work;

	cvr_draw_work_set_widget_size(start_w, start_h);
	out = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 800, 700);
	ref = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 800, 700);
	cvr_window_redraw(st);
	paint_scaled_clipped(out, st, start_w, start_h);
	g_assert_true(st->paint_backing_valid);
	cache_size = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(cache_size, ==, 3);

	cvr_resize_begin(st, start_w, start_h, 100.0, 100.0);
	for (gint i = 1; i <= 16; i++)
	{
		cvr_resize_motion(st, 100.0 + i * 5.0, 100.0 + i * 4.0);
		end_w = st->cfg.window_width;
		end_h = st->cfg.window_height;
		cvr_draw_work_set_widget_size(end_w, end_h);
		cvr_draw_work_reset();
		paint_scaled_clipped(out, st, end_w, end_h);
		g_assert_true(st->paint_backing_valid);
		cache_now = g_hash_table_size(st->thumb_cache);
		g_assert_cmpuint(cache_now, ==, cache_size);
		g_assert_cmpuint(cvr_draw_work_get().index_thumb_paints, ==, 3);
	}
	cvr_draw_work_reset();
	cvr_resize_release(st, 100.0 + 16 * 5.0, 100.0 + 16 * 4.0);
	work = cvr_draw_work_get();
	g_assert_cmpuint(work.scale_ops, ==, 1);
	g_assert_cmpint(work.last_scale_interp, ==, GDK_INTERP_BILINEAR);
	end_w = st->cfg.window_width;
	end_h = st->cfg.window_height;
	g_assert_false(cvr_resize_is_active(st));
	cvr_cover_physical_size(st, end_w, end_h, 1.0, &pw, &ph);
	g_assert_nonnull(st->scaled_cover);
	g_assert_cmpint(st->scaled_w, ==, pw);
	g_assert_cmpint(st->scaled_h, ==, ph);
	g_assert_cmpint(gdk_pixbuf_get_width(st->scaled_cover), ==, pw);
	g_assert_cmpint(gdk_pixbuf_get_height(st->scaled_cover), ==, ph);

	cvr_draw_work_set_widget_size(end_w, end_h);
	cvr_draw_work_reset();
	paint_scaled_clipped(out, st, end_w, end_h);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	cache_now = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(cache_now, ==, cache_size);
	st->title_scroll = 9;
	cvr_queue_title_redraw(st);
	g_assert_true(st->redraw_area_pending);
	cvr_draw_work_reset();
	paint_scaled_clipped(out, st, end_w, end_h);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().index_thumb_paints, ==, 0);
	cache_now = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(cache_now, ==, cache_size);
	cairo_surface_destroy(ref);
	ref = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 800, 700);
	cvr_window_redraw(st);
	paint_scaled_clipped(ref, st, end_w, end_h);
	assert_surface_region_equal(out, ref, end_w, end_h);

	cairo_surface_destroy(out);
	out = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 800, 700);
	cvr_draw_work_reset();
	paint_scaled_clipped(out, st, end_w, end_h);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	cache_now = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(cache_now, ==, cache_size);
	assert_surface_region_equal(out, ref, end_w, end_h);
	cairo_surface_destroy(out);
	cairo_surface_destroy(ref);
	dirty_state_free(st);
	dirty_fixture_free(f);
}

void cvr_add_resize_settle_tests(void)
{
	g_test_add_func("/coverviewerxp/resize-release-stale-alloc-target", test_release_target_ignores_stale_alloc);
	g_test_add_func("/coverviewerxp/resize-prereduced-shrink-source", test_prereduced_shrink_scales_from_cache);
	g_test_add_func("/coverviewerxp/resize-area-lag-during-drag", test_area_resize_lag_during_drag);
	g_test_add_func("/coverviewerxp/resize-abort-saves-geometry-once", test_resize_abort_saves_geometry_once);
	g_test_add_func("/coverviewerxp/resize-endings-stop-motion-until-next-begin", test_resize_endings_stop_motion_until_next_begin);
	g_test_add_func("/coverviewerxp/resize-non-grip-settle-debounce", test_resize_non_grip_settle_debounce);
	g_test_add_func("/coverviewerxp/resize-churn-preserves-thumbs",
			test_resize_churn_preserves_thumbs_and_settle);
}
