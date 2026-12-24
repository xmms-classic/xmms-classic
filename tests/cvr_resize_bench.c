/* Shared CoverViewerXP resize-sequence benchmark driver.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "cvr_resize_bench.h"

#include <cairo.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>

#include "General/coverviewerxp/cvr_draw.h"
#include "General/coverviewerxp/cvr_frame.h"
#include "General/coverviewerxp/cvr_resize.h"
#include "General/coverviewerxp/cvr_ui.h"
#include "xmms/skin.h"

#define BENCH_START_X 100.0
#define BENCH_START_Y 100.0
#define BENCH_DELTA_X 350.0
#define BENCH_DELTA_Y 290.0

void cvr_bench_run_resize_sequence(gint steps, gint cover_px, gdouble *elapsed_ms)
{
	Skin *saved_skin = skin;
	CvrState *st;
	cairo_surface_t *surface;
	cairo_t *cr;
	gint64 start_us, end_us;
	gint last_w = CVR_MIN_WIDTH, last_h = CVR_MIN_HEIGHT;
	gint i;

	if (steps < 2)
		steps = 2;
	skin = NULL;
	st = cvr_state_new();
	st->cfg.skinned = FALSE;
	st->cfg.preserve_ratio = TRUE;
	st->cfg.show_title = FALSE;
	st->cfg.show_buttons = FALSE;
	st->cfg.show_index = FALSE;
	st->cfg.lyrics_enabled = FALSE;
	st->cfg.slideshow = FALSE;
	st->cover_pixbuf = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8,
					  cover_px, cover_px);
	g_assert_nonnull(st->cover_pixbuf);
	gdk_pixbuf_fill(st->cover_pixbuf, 0xff8040ffu);

	surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 900, 850);
	cr = cairo_create(surface);
	cairo_surface_destroy(surface);

	start_us = g_get_monotonic_time();
	cvr_resize_begin(st, CVR_MIN_WIDTH, CVR_MIN_HEIGHT,
			 BENCH_START_X, BENCH_START_Y);
	for (i = 0; i < steps; i++)
	{
		gdouble dx = BENCH_DELTA_X * i / (steps - 1);
		gdouble dy = BENCH_DELTA_Y * i / (steps - 1);

		cvr_resize_motion(st, BENCH_START_X + dx, BENCH_START_Y + dy);
		cvr_resize_flush_pending(st);
		last_w = st->cfg.window_width;
		last_h = st->cfg.window_height;
		cvr_draw_paint_interior(st, cr, last_w, last_h, 1.0);
	}
	cvr_resize_release(st, BENCH_START_X + BENCH_DELTA_X,
			   BENCH_START_Y + BENCH_DELTA_Y);
	last_w = st->cfg.window_width;
	last_h = st->cfg.window_height;
	cvr_draw_paint_interior(st, cr, last_w, last_h, 1.0);
	end_us = g_get_monotonic_time();

	g_assert_nonnull(st->scaled_cover);
	g_assert_cmpint(st->scaled_w, >, 0);
	g_assert_cmpint(st->scaled_h, >, 0);
	g_assert_cmpint(cairo_surface_status(cairo_get_target(cr)), ==,
			CAIRO_STATUS_SUCCESS);

	if (elapsed_ms)
		*elapsed_ms = (end_us - start_us) / 1000.0;

	cairo_destroy(cr);
	skin = saved_skin;
	cvr_state_free(st);
	g_assert_true(skin == saved_skin);
}
