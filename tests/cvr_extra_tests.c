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

#include "General/coverviewerxp/cvr_covers.h"
#include "General/coverviewerxp/cvr_draw.h"
#include "General/coverviewerxp/cvr_thumb.h"
#include "General/coverviewerxp/cvr_title.h"
#include "General/coverviewerxp/cvr_ui.h"
#include "cvr_async_tests.h"
#include "cvr_draw_work.h"
#include "cvr_extra_tests.h"
#include "cvr_stub_skin.h"
#include "cvr_test_paint.h"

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
	cvr_test_paint_unscaled(st, cr, W, H);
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
	cvr_test_paint_unscaled(st, cr, W, H);
	thumb = find_thumb_draw(&matches);
	g_assert_cmpuint(matches, ==, 1);
	top_y = thumb->ydest;

	st->lyrics_scroll = 12;
	cvr_stub_skin_reset();
	cvr_test_paint_unscaled(st, cr, W, H);
	thumb = find_thumb_draw(&matches);
	g_assert_cmpuint(matches, ==, 1);
	mid_y = thumb->ydest;
	g_assert_cmpint(mid_y, >, top_y);

	st->lyrics_scroll = LYRIC_LINES - 1;
	cvr_stub_skin_reset();
	cvr_test_paint_unscaled(st, cr, W, H);
	thumb = find_thumb_draw(&matches);
	g_assert_cmpuint(matches, ==, 1);
	low_y = thumb->ydest;
	g_assert_cmpint(low_y, >, mid_y);
	g_assert_cmpint(low_y, ==, l.body_y + l.body_h - 18);

	/* Negative and out-of-range scroll clamp to the track ends. */
	st->lyrics_scroll = -5;
	cvr_stub_skin_reset();
	cvr_test_paint_unscaled(st, cr, W, H);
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
	cvr_test_paint_unscaled(st, cr, W, H);
	find_thumb_draw(&matches);
	g_assert_cmpuint(matches, ==, 1);

	/* Lyrics hidden. */
	st->lyrics_visible = FALSE;
	cvr_stub_skin_reset();
	cvr_test_paint_unscaled(st, cr, W, H);
	find_thumb_draw(&matches);
	g_assert_cmpuint(matches, ==, 0);
	st->lyrics_visible = TRUE;

	/* Index strip active with more than one cover. */
	g_ptr_array_add(paths, g_strdup("cvr-missing-a.png"));
	g_ptr_array_add(paths, g_strdup("cvr-missing-b.png"));
	covers.paths = paths;
	st->covers = &covers;
	st->cfg.show_index = TRUE;
	cvr_stub_skin_reset();
	cvr_test_paint_unscaled(st, cr, W, H);
	find_thumb_draw(&matches);
	g_assert_cmpuint(matches, ==, 0);

	/* One cover keeps the index strip off, so the thumb returns. */
	g_ptr_array_set_size(paths, 1);
	cvr_stub_skin_reset();
	cvr_test_paint_unscaled(st, cr, W, H);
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
	cvr_test_paint_unscaled(st, cr, W, H);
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
	g_assert_cmpint(l.body_y + l.body_h, ==, H - l.frame_bottom);
	g_assert_cmpint(l.index_y, ==, l.body_y + l.body_h);
	g_assert_true(l.controls);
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
	cvr_test_paint_unscaled(st, cr, W, H);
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

static void test_async_rapid_skips_reject_stale(void)
{
	DirtyFixture *f = dirty_fixture_new();
	LoadGate gate;
	gchar *dir_a = g_build_filename(f->root, "a", NULL);
	gchar *dir_b = g_build_filename(f->root, "b", NULL);
	gchar *dir_c = g_build_filename(f->root, "c", NULL);
	gchar *track_a;
	gchar *track_b;
	gchar *track_c;
	gchar *cover;
	CvrState *st;

	load_gate_init(&gate);
	cover = make_cover(dir_a, "01-red.png", 0xff0000ffu, 64, 64);
	g_free(cover);
	cover = make_cover(dir_b, "02-blue.png", 0x0000ffffu, 64, 64);
	g_free(cover);
	cover = make_cover(dir_c, "03-green.png", 0x00ff00ffu, 64, 64);
	g_free(cover);
	track_a = write_track(dir_a, "Artist - Alpha.mp3");
	track_b = write_track(dir_b, "Artist - Beta.mp3");
	track_c = write_track(dir_c, "Artist - Gamma.mp3");
	st = async_state_new(f, dir_a, "Artist - Alpha.mp3", "Artist - Alpha");
	g_assert_cmphex(pixbuf_pixel(st->cover_pixbuf), ==, 0xff0000ffu);
	load_gate_arm(&gate, st->load_generation + 1);
	cvr_load_set_test_hook(load_gate_hook, &gate);
	g_free(st->cfg.cover_directory);
	st->cfg.cover_directory = g_strdup(dir_b);
	cvr_window_update_track(st, track_b, "Artist - Beta");
	load_gate_wait(&gate);
	g_free(st->cfg.cover_directory);
	st->cfg.cover_directory = g_strdup(dir_a);
	cvr_window_update_track(st, track_a, "Artist - Alpha");
	load_gate_arm(&gate, st->load_generation);
	load_gate_release(&gate);
	load_gate_wait(&gate);
	g_assert_null(st->info);
	g_assert_cmpuint(st->loaded_generation, ==, 1);
	g_assert_cmphex(pixbuf_pixel(st->cover_pixbuf), ==, 0xff0000ffu);
	load_gate_release(&gate);
	cvr_load_wait(st);
	g_assert_cmpstr(st->info->title, ==, "Alpha");
	g_assert_cmphex(pixbuf_pixel(st->cover_pixbuf), ==, 0xff0000ffu);
	g_assert_cmpuint(st->loaded_generation, ==, st->load_generation);
	g_assert_cmpuint(st->load_generation, ==, 3);
	g_free(st->cfg.cover_directory);
	st->cfg.cover_directory = g_strdup(dir_b);
	cvr_window_update_track(st, track_b, "Artist - Beta");
	g_free(st->cfg.cover_directory);
	st->cfg.cover_directory = g_strdup(dir_c);
	cvr_window_update_track(st, track_c, "Artist - Gamma");
	cvr_load_wait(st);
	g_assert_cmpstr(st->info->title, ==, "Gamma");
	g_assert_cmphex(pixbuf_pixel(st->cover_pixbuf), ==, 0x00ff00ffu);
	g_assert_cmpuint(st->loaded_generation, ==, st->load_generation);
	cvr_state_free(st);
	load_gate_clear(&gate);
	g_free(track_a);
	g_free(track_b);
	g_free(track_c);
	g_free(dir_a);
	g_free(dir_b);
	g_free(dir_c);
	dirty_fixture_free(f);
}

static void test_async_selection_rejects_stale(void)
{
	DirtyFixture *f = dirty_fixture_new();
	LoadGate gate;
	gchar *dir = g_build_filename(f->root, "covers", NULL);
	gchar *cover;
	gchar *track;
	CvrState *st;
	guint64 initial_gen;

	load_gate_init(&gate);
	cover = make_cover(dir, "01-red.png", 0xff0000ffu, 64, 64);
	g_free(cover);
	cover = make_cover(dir, "02-blue.png", 0x0000ffffu, 64, 64);
	g_free(cover);
	track = write_track(dir, "Artist - Song.mp3");
	st = async_state_new(f, dir, "Artist - Song.mp3", "Artist - Song");
	g_assert_cmpuint(st->covers->paths->len, ==, 2);
	g_assert_cmpuint(st->cover_index, ==, 0);
	g_assert_cmphex(pixbuf_pixel(st->cover_pixbuf), ==, 0xff0000ffu);
	initial_gen = st->loaded_generation;
	load_gate_arm(&gate, st->load_generation + 1);
	cvr_load_set_test_hook(load_gate_hook, &gate);
	cvr_window_set_cover(st, 1);
	load_gate_wait(&gate);
	cvr_window_set_cover(st, 0);
	load_gate_arm(&gate, st->load_generation);
	load_gate_release(&gate);
	load_gate_wait(&gate);
	g_assert_cmpuint(st->cover_index, ==, 0);
	g_assert_cmpuint(st->loaded_generation, ==, initial_gen);
	g_assert_cmphex(pixbuf_pixel(st->cover_pixbuf), ==, 0xff0000ffu);
	load_gate_release(&gate);
	cvr_load_wait(st);
	g_assert_cmphex(pixbuf_pixel(st->cover_pixbuf), ==, 0xff0000ffu);
	g_assert_cmpuint(st->loaded_generation, ==, st->load_generation);
	cvr_state_free(st);
	load_gate_clear(&gate);
	g_free(track);
	g_free(dir);
	dirty_fixture_free(f);
}

static void test_async_cover_decode_bounded(void)
{
	DirtyFixture *f = dirty_fixture_new();
	gchar *dir = g_build_filename(f->root, "large", NULL);
	gchar *huge = g_build_filename(f->root, "huge", NULL);
	gchar *huge_path;
	const guint8 huge_png[] = {
		0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a,
		0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
		0x00, 0x00, 0x9c, 0x40, 0x00, 0x00, 0x9c, 0x40,
		0x08, 0x06, 0x00, 0x00, 0x00, 0x51, 0x0c, 0x0e,
		0x05, 0x00, 0x06, 0x2f, 0x83, 0x49, 0x44, 0x41,
		0x54, 0x78,
	};
	gchar *cover;
	GdkPixbuf *src, *decoded;
	gchar *buffer = NULL;
	gsize length = 0;
	GBytes *bytes;
	gboolean written;
	CvrState *st;

	cvr_draw_work_reset();
	cover = make_cover(dir, "big.png", 0xff0000ffu, 1200, 800);
	g_free(cover);
	st = async_state_new(f, dir, "Artist - Song.mp3", "Artist - Song");
	g_assert_cmphex(pixbuf_pixel(st->cover_pixbuf), ==, 0xff0000ffu);
	g_assert_cmpint(gdk_pixbuf_get_width(st->cover_pixbuf), ==, 600);
	g_assert_cmpint(gdk_pixbuf_get_height(st->cover_pixbuf), ==, 400);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	cvr_state_free(st);

	src = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 1200, 800);
	g_assert_nonnull(src);
	gdk_pixbuf_fill(src, 0x00ff00ffu);
	g_assert_true(gdk_pixbuf_save_to_bufferv(src, &buffer, &length,
						"png", NULL, NULL, NULL));
	g_object_unref(src);
	bytes = g_bytes_new_take(buffer, length);
	decoded = cvr_pixbuf_from_bytes_bounded(bytes, 600, NULL);
	g_assert_nonnull(decoded);
	g_assert_cmpint(gdk_pixbuf_get_width(decoded), ==, 600);
	g_assert_cmpint(gdk_pixbuf_get_height(decoded), ==, 400);
	g_assert_cmphex(pixbuf_pixel(decoded), ==, 0x00ff00ffu);
	g_object_unref(decoded);
	g_bytes_unref(bytes);
	bytes = g_bytes_new_static(huge_png, sizeof huge_png);
	g_assert_null(cvr_pixbuf_from_bytes_bounded(bytes, 600, NULL));
	g_bytes_unref(bytes);

	g_mkdir_with_parents(huge, 0700);
	huge_path = g_build_filename(huge, "huge.png", NULL);
	written = g_file_set_contents(huge_path, (const gchar *) huge_png,
				      sizeof huge_png, NULL);
	g_assert_true(written);
	g_free(huge_path);
	st = async_state_new(f, huge, "Artist - Huge.mp3", "Artist - Huge");
	g_assert_cmpuint(st->covers->paths->len, ==, 1);
	g_assert_null(st->cover_pixbuf);
	g_assert_cmpuint(st->loaded_generation, ==, st->load_generation);
	cvr_state_free(st);
	g_free(dir);
	g_free(huge);
	dirty_fixture_free(f);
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
	g_test_add_func("/coverviewerxp/async-rapid-skips-reject-stale",
			test_async_rapid_skips_reject_stale);
	g_test_add_func("/coverviewerxp/async-selection-rejects-stale",
			test_async_selection_rejects_stale);
	g_test_add_func("/coverviewerxp/async-cover-decode-bounded",
			test_async_cover_decode_bounded);
}
