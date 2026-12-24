/* Headless resize coalescing and cover settle tests for CoverViewerXP.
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

#include "General/coverviewerxp/cvr_draw.h"
#include "General/coverviewerxp/cvr_frame.h"
#include "General/coverviewerxp/cvr_resize.h"
#include "General/coverviewerxp/cvr_ui.h"
#include "xmms/widget.h"
#include "xmms/skinnedwin.h"
#include "xmms/vis.h"
#include "xmms/main.h"
#include "cvr_draw_work.h"
#include "cvr_resize_bench.h"
#include "cvr_stub_skin.h"

extern void __real_cvr_config_save(const CvrConfig *cfg);
extern void __real_cvr_window_apply_skin_size(CvrState *st, gint skin_w, gint skin_h);
void cvr_add_resize_settle_tests(void);

static guint config_save_calls;
static guint apply_skin_size_calls;
static gboolean intercept_config_save;
static gchar *old_user_dir;

void __wrap_cvr_config_save(const CvrConfig *cfg)
{
	if (intercept_config_save)
	{
		config_save_calls++;
		return;
	}
	__real_cvr_config_save(cfg);
}

void __wrap_cvr_window_apply_skin_size(CvrState *st, gint skin_w, gint skin_h)
{
	apply_skin_size_calls++;
	__real_cvr_window_apply_skin_size(st, skin_w, skin_h);
}

static GdkPixbuf *cover_new(gint width, gint height)
{
	GdkPixbuf *pix = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, width, height);

	g_assert_nonnull(pix);
	gdk_pixbuf_fill(pix, 0xff8040ffu);
	return pix;
}

static CvrState *resize_state_new(gboolean skinned, gint cover_w, gint cover_h)
{
	gchar *tmp = g_dir_make_tmp("cvr-resize-XXXXXX", NULL);
	CvrState *st;

	g_assert_nonnull(tmp);
	old_user_dir = g_strdup(g_getenv("XMMS_USER_DIR"));
	g_setenv("XMMS_USER_DIR", tmp, TRUE);
	g_free(tmp);
	config_save_calls = 0;
	apply_skin_size_calls = 0;
	intercept_config_save = TRUE;
	st = cvr_state_new();

	st->cfg.skinned = skinned;
	st->cfg.preserve_ratio = TRUE;
	st->cfg.show_title = FALSE;
	st->cfg.show_buttons = FALSE;
	st->cfg.show_index = FALSE;
	st->cfg.lyrics_enabled = FALSE;
	st->cfg.slideshow = FALSE;
	if (cover_w > 0)
		st->cover_pixbuf = cover_new(cover_w, cover_h);
	cvr_stub_skin_set(skinned);
	cfg.doublesize = 0;
	return st;
}

static void resize_state_free(CvrState *st)
{
	intercept_config_save = FALSE;
	cvr_state_free(st);
	if (old_user_dir)
		g_setenv("XMMS_USER_DIR", old_user_dir, TRUE);
	else
		g_unsetenv("XMMS_USER_DIR");
	g_clear_pointer(&old_user_dir, g_free);
	cvr_stub_skin_set(FALSE);
	cfg.doublesize = 0;
}

static cairo_t *test_cr_new(void)
{
	cairo_surface_t *surface = cairo_image_surface_create(
		CAIRO_FORMAT_ARGB32, 1200, 1100);
	cairo_t *cr = cairo_create(surface);

	cairo_surface_destroy(surface);
	return cr;
}

static guint32 pixel_at(cairo_t *cr, gint x, gint y)
{
	cairo_surface_t *surface = cairo_get_target(cr);
	guchar *data;
	gint stride;

	cairo_surface_flush(surface);
	data = cairo_image_surface_get_data(surface);
	stride = cairo_image_surface_get_stride(surface);
	return ((guint32 *) (data + y * stride))[x] & 0x00ffffffu;
}

static void assert_letterboxed(cairo_t *cr, CvrState *st, gint w, gint h)
{
	CvrLayout l;
	gint sw = gdk_pixbuf_get_width(st->cover_pixbuf);
	gint sh = gdk_pixbuf_get_height(st->cover_pixbuf);
	gdouble scale = (gdouble) (w - 8) / sw;
	gint dw, dh, dx, dy;

	cvr_layout_compute(st, w, h, &l);
	if ((gdouble) (h - 8) / sh < scale)
		scale = (gdouble) (h - 8) / sh;
	dw = MAX(1, (gint) (sw * scale));
	dh = MAX(1, (gint) (sh * scale));
	dx = l.cover_x + (l.cover_w - dw) / 2;
	dy = l.cover_y + (l.cover_h - dh) / 2;
	g_assert_cmpint(dx - l.cover_x, >, 6);
	g_assert_cmpuint(pixel_at(cr, dx + 4, dy + 4), ==, 0xff8040u);
	g_assert_cmpuint(pixel_at(cr, l.cover_x + 2, dy + dh / 2), !=, 0xff8040u);
	g_assert_cmpuint(pixel_at(cr, l.cover_x + l.cover_w - 3, dy + dh / 2),
			 !=, 0xff8040u);
}

static void test_resize_skinned_step_zero_drift(void)
{
	gint expect_w, expect_h;
	CvrState *st = resize_state_new(TRUE, 0, 0);
	cfg.doublesize = 1;
	g_assert_cmpfloat(cvr_window_lscale(st), ==, 2.0);

	cvr_resize_begin(st, 275, 288, 200.0, 200.0);
	guint sid = st->resize_source_id;

	g_assert_cmpuint(sid, ==, 0);
	cvr_resize_motion(st, 240.0, 215.0);
	sid = st->resize_source_id;
	g_assert_cmpuint(sid, !=, 0);
	cvr_resize_motion(st, 360.0, 290.0);
	cvr_resize_motion(st, 250.0, 190.0);
	cvr_resize_motion(st, 390.0, 275.0);
	cvr_resize_motion(st, 306.0, 262.0);
	g_assert_cmpuint(st->resize_source_id, ==, sid);
	g_assert_cmpuint(apply_skin_size_calls, ==, 0);
	g_assert_nonnull(g_main_context_find_source_by_id(NULL, sid));

	cvr_frame_resize_from(275, 288, (306.0 - 200.0) / 2.0,
			      (262.0 - 200.0) / 2.0, TRUE, &expect_w, &expect_h);
	g_assert_cmpint(expect_w, ==, 325);
	g_assert_cmpint(expect_h, ==, 317);
	g_assert_cmpint(cvr_resize_idle_cb(st), ==, G_SOURCE_REMOVE);
	g_assert_cmpuint(st->resize_source_id, ==, 0);
	g_assert_null(g_main_context_find_source_by_id(NULL, sid));
	g_assert_cmpuint(apply_skin_size_calls, ==, 1);
	g_assert_cmpint(st->cfg.window_width, ==, expect_w);
	g_assert_cmpint(st->cfg.window_height, ==, expect_h);

	cvr_resize_motion(st, -800.0, -700.0);
	cvr_resize_flush_pending(st);
	g_assert_cmpint(st->cfg.window_width, ==, CVR_MIN_WIDTH);
	g_assert_cmpint(st->cfg.window_height, ==, CVR_MIN_HEIGHT);

	cvr_resize_motion(st, 306.0, 262.0);
	cvr_resize_flush_pending(st);
	g_assert_cmpint(st->cfg.window_width, ==, 325);
	g_assert_cmpint(st->cfg.window_height, ==, 317);
	g_assert_cmpuint(config_save_calls, ==, 0);
	resize_state_free(st);
}

static void test_resize_unskinned_continuous_zero_drift(void)
{
	CvrState *st = resize_state_new(FALSE, 0, 0);
	gint w, h, once_w, once_h;
	guint sid;

	cvr_resize_begin(st, 275, 288, 50.0, 60.0);
	for (gint i = 1; i <= 25; i++)
	{
		cvr_resize_motion(st, 50.0 + i * 3.37, 60.0 + i * 2.63);
		g_assert_cmpuint(apply_skin_size_calls, ==, 0);
	}
	sid = st->resize_source_id;
	g_assert_cmpuint(sid, !=, 0);
	while (g_main_context_pending(NULL))
		g_main_context_iteration(NULL, FALSE);
	g_assert_cmpuint(st->resize_source_id, ==, 0);
	g_assert_null(g_main_context_find_source_by_id(NULL, sid));
	g_assert_cmpuint(apply_skin_size_calls, ==, 1);
	g_assert_cmpint(st->cfg.window_width, ==, 275 + (gint) (25 * 3.37));
	g_assert_cmpint(st->cfg.window_height, ==, 288 + (gint) (25 * 2.63));

	cvr_frame_resize_from(275, 288, 25 * 3.37, 25 * 2.63, FALSE, &once_w,
			      &once_h);
	g_assert_cmpint(st->cfg.window_width, ==, once_w);
	g_assert_cmpint(st->cfg.window_height, ==, once_h);

	cvr_resize_target_from(st, 50.0 - 500.0, 60.0 - 400.0, &w, &h);
	g_assert_cmpint(w, ==, CVR_MIN_WIDTH);
	g_assert_cmpint(h, ==, CVR_MIN_HEIGHT);
	g_assert_cmpuint(config_save_calls, ==, 0);
	resize_state_free(st);
}

static void test_resize_release_flushes_and_saves_once(void)
{
	CvrState *st = resize_state_new(FALSE, 3000, 3000);
	cairo_t *cr = test_cr_new();
	gint expect_w, expect_h;
	guint sid;

	cvr_draw_paint_interior(st, cr, 400, 320, 1.0);
	cvr_draw_work_reset();
	cvr_draw_paint_interior(st, cr, 400, 320, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);

	cvr_resize_begin(st, 400, 320, 100.0, 100.0);
	for (gint i = 1; i <= 6; i++)
		cvr_resize_motion(st, 100.0 + i * 5.0, 100.0 + i * 4.0);
	sid = st->resize_source_id;
	g_assert_cmpuint(sid, !=, 0);
	g_assert_cmpuint(config_save_calls, ==, 0);
	g_assert_cmpuint(apply_skin_size_calls, ==, 0);

	cvr_draw_work_reset();
	cvr_resize_release(st, 218.5, 176.25);
	g_assert_false(st->resizing);
	g_assert_cmpuint(st->resize_source_id, ==, 0);
	g_assert_null(g_main_context_find_source_by_id(NULL, sid));
	g_assert_cmpint(st->cfg.window_width, ==, 400 + (gint) 118.5);
	g_assert_cmpint(st->cfg.window_height, ==, 320 + (gint) 76.25);
	expect_w = st->cfg.window_width;
	expect_h = st->cfg.window_height;
	g_assert_cmpuint(apply_skin_size_calls, ==, 1);
	g_assert_cmpuint(config_save_calls, ==, 1);

	CvrDrawWork work = cvr_draw_work_get();
	g_assert_cmpuint(work.scale_ops, ==, 1);
	g_assert_cmpint(work.last_scale_src_w, ==, 3000);
	g_assert_cmpint(work.last_scale_src_h, ==, 3000);
	g_assert_cmpint(work.last_scale_interp, ==, GDK_INTERP_BILINEAR);

	cvr_draw_work_reset();
	cvr_draw_paint_interior(st, cr, expect_w, expect_h, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);

	while (g_main_context_pending(NULL))
		g_main_context_iteration(NULL, FALSE);
	g_assert_cmpuint(apply_skin_size_calls, ==, 1);
	g_assert_cmpuint(config_save_calls, ==, 1);
	cairo_destroy(cr);
	resize_state_free(st);
}

static void test_resize_intermediate_prereduced(void)
{
	CvrState *st = resize_state_new(FALSE, 3000, 3000);
	cairo_t *cr = test_cr_new();
	CvrDrawWork work;

	cvr_draw_paint_interior(st, cr, 460, 300, 1.0);
	gint crisp_w = st->scaled_w, crisp_h = st->scaled_h;

	cvr_resize_begin(st, 460, 300, 300.0, 300.0);
	cvr_draw_work_reset();
	for (gint i = 1; i <= 24; i++)
	{
		gint pw, ph;

		cvr_resize_motion(st, 300.0 + i * 8.0, 300.0 + i * 4.0);
		cvr_resize_flush_pending(st);
		cvr_draw_paint_interior(st, cr, st->cfg.window_width,
					st->cfg.window_height, 1.0);
		g_assert_nonnull(st->prereduced_cover);
		gint rw = gdk_pixbuf_get_width(st->prereduced_cover);
		gint rh = gdk_pixbuf_get_height(st->prereduced_cover);

		cvr_cover_physical_size(st, st->cfg.window_width, st->cfg.window_height, 1.0, &pw, &ph);
		g_assert_cmpint(rw, <=, 2 * pw);
		g_assert_cmpint(rh, <=, 2 * ph);
		g_assert_cmpint(st->scaled_w, ==, crisp_w);
		g_assert_cmpint(st->scaled_h, ==, crisp_h);
	}
	cvr_draw_paint_interior(st, cr, st->cfg.window_width, st->cfg.window_height, 1.0);
	assert_letterboxed(cr, st, st->cfg.window_width, st->cfg.window_height);
	work = cvr_draw_work_get();
	g_assert_cmpuint(work.image_loads, ==, 0);
	g_assert_cmpuint(work.scale_ops, <, 24 / 2);

	cvr_draw_work_reset();
	cvr_resize_release(st, 300.0 + 25 * 8.0, 300.0 + 25 * 4.0);
	work = cvr_draw_work_get();
	g_assert_cmpuint(work.scale_ops, ==, 1);
	g_assert_cmpint(work.last_scale_src_w, ==, 3000);
	g_assert_cmpint(work.last_scale_interp, ==, GDK_INTERP_BILINEAR);
	g_assert_false(cvr_resize_is_active(st));

	cvr_draw_work_reset();
	cvr_draw_paint_interior(st, cr, st->cfg.window_width, st->cfg.window_height, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	assert_letterboxed(cr, st, st->cfg.window_width, st->cfg.window_height);
	cairo_destroy(cr);
	resize_state_free(st);
}

static void test_resize_non_grip_settle_debounce(void)
{
	CvrState *st = resize_state_new(FALSE, 3000, 3000);
	cairo_t *cr = test_cr_new();
	guint id1, id2;

	cvr_draw_paint_interior(st, cr, 400, 300, 1.0);
	gint crisp_w = st->scaled_w;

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
	g_assert_cmpint(cvr_draw_work_get().last_scale_interp,
			==, GDK_INTERP_BILINEAR);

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
	resize_state_free(st);
}

static void test_resize_intermediate_cover_change(void)
{
	CvrState *st = resize_state_new(FALSE, 3000, 3000);
	cairo_t *cr = test_cr_new();

	cvr_resize_begin(st, 400, 300, 0.0, 0.0);
	cvr_resize_motion(st, 60.0, 40.0);
	cvr_resize_flush_pending(st);
	cvr_draw_paint_interior(st, cr, st->cfg.window_width, st->cfg.window_height, 1.0);
	g_assert_nonnull(st->prereduced_cover);
	g_assert_cmpint(gdk_pixbuf_get_width(st->prereduced_cover), >, 0);

	GdkPixbuf *next_cover = cover_new(2000, 3000);

	g_object_unref(st->cover_pixbuf);
	st->cover_pixbuf = next_cover;
	cvr_draw_paint_interior(st, cr, st->cfg.window_width + 40,
				st->cfg.window_height + 20, 1.0);
	g_assert_nonnull(st->prereduced_cover);
	g_assert_cmpint(gdk_pixbuf_get_width(st->prereduced_cover), <=,
			gdk_pixbuf_get_width(st->cover_pixbuf));
	cairo_destroy(cr);
	resize_state_free(st);
}

static void test_resize_cancel_and_free_sources(void)
{
	CvrState *st = resize_state_new(FALSE, 2000, 2000);
	guint rid, sid;

	cvr_resize_begin(st, 300, 250, 0.0, 0.0);
	cvr_resize_motion(st, 50.0, 40.0);
	rid = st->resize_source_id;
	g_assert_nonnull(g_main_context_find_source_by_id(NULL, rid));
	cvr_state_free(st);
	g_assert_null(g_main_context_find_source_by_id(NULL, rid));

	st = resize_state_new(FALSE, 2000, 2000);
	st->cfg.window_width = 360;
	st->cfg.window_height = 280;
	cvr_resize_size_changed(st);
	sid = st->settle_source_id;
	g_assert_nonnull(g_main_context_find_source_by_id(NULL, sid));
	cvr_resize_cancel(st);
	g_assert_cmpuint(st->settle_source_id, ==, 0);
	g_assert_cmpuint(st->resize_source_id, ==, 0);
	g_assert_null(g_main_context_find_source_by_id(NULL, sid));

	cvr_resize_size_changed(st);
	sid = st->settle_source_id;
	g_assert_cmpuint(sid, !=, 0);
	cvr_state_free(st);
	g_assert_null(g_main_context_find_source_by_id(NULL, sid));
	while (g_main_context_pending(NULL))
		g_main_context_iteration(NULL, FALSE);
}

static void test_cover_crisp_cache_key(void)
{
	CvrState *st = resize_state_new(FALSE, 1200, 900);
	cairo_t *cr = test_cr_new();

	cvr_draw_paint_interior(st, cr, 500, 360, 1.0);
	gint pw1 = st->scaled_w, ph1 = st->scaled_h;

	g_assert_cmpint(pw1, !=, 500);
	cvr_draw_work_reset();
	cvr_draw_paint_interior(st, cr, 500, 360, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);

	st->cfg.preserve_ratio = FALSE;
	cvr_draw_work_reset();
	cvr_draw_paint_interior(st, cr, 500, 360, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 1);
	g_assert_cmpint(st->scaled_w, ==, 500);
	g_assert_cmpint(st->scaled_h, ==, 360);
	g_assert_false(st->scaled_ratio);

	cvr_draw_work_reset();
	cvr_draw_paint_interior(st, cr, 500, 360, 2.0);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 1);
	g_assert_cmpint(st->scaled_w, ==, 1000);
	g_assert_cmpint(st->scaled_h, ==, 720);
	cvr_draw_work_reset();
	cvr_draw_paint_interior(st, cr, 500, 360, 2.0);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	cairo_destroy(cr);
	resize_state_free(st);
}

static void test_resize_benchmark(void)
{
	gdouble ms = 0.0;
	Skin *saved_skin;

	cvr_stub_skin_set(TRUE);
	saved_skin = skin;
	cvr_bench_run_resize_sequence(96, 3000, &ms);
	g_assert_true(skin == saved_skin);
	g_test_message("cvr-resize-bench: steps=96 cover=3000x3000 elapsed_ms=%.3f",
		       ms);
}

void cvr_add_resize_tests(void)
{
	g_test_add_func("/coverviewerxp/resize-skinned-step-zero-drift", test_resize_skinned_step_zero_drift);
	g_test_add_func("/coverviewerxp/resize-unskinned-continuous-zero-drift", test_resize_unskinned_continuous_zero_drift);
	g_test_add_func("/coverviewerxp/resize-release-flush-save-once", test_resize_release_flushes_and_saves_once);
	g_test_add_func("/coverviewerxp/resize-intermediate-prereduced", test_resize_intermediate_prereduced);
	g_test_add_func("/coverviewerxp/resize-non-grip-settle-debounce", test_resize_non_grip_settle_debounce);
	g_test_add_func("/coverviewerxp/resize-intermediate-cover-change", test_resize_intermediate_cover_change);
	g_test_add_func("/coverviewerxp/resize-cancel-and-free-sources", test_resize_cancel_and_free_sources);
	g_test_add_func("/coverviewerxp/cover-crisp-cache-key", test_cover_crisp_cache_key);
	g_test_add_func("/coverviewerxp/resize-benchmark", test_resize_benchmark);
	cvr_add_resize_settle_tests();
}
