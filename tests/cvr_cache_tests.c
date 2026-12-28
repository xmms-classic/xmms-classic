/* Headless cache tests for CoverViewerXP.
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

#include "General/coverviewerxp/cvr_draw.h"
#include "General/coverviewerxp/cvr_cache.h"
#include "General/coverviewerxp/cvr_ui.h"
#include "cvr_draw_tests.h"
#include "cvr_draw_work.h"
#include "cvr_stub_skin.h"

#define CW 400
#define CH 300

typedef struct
{
	gchar *root;
	gchar *user;
	gchar *data;
	gchar *assets;
	gchar *album1;
	gchar *album2;
	gchar *covers2;
	gchar *track1;
	gchar *track2;
	gchar *old_user;
	gchar *old_data;
} CacheFixture;

static void remove_tree(const gchar *path)
{
	GDir *dir = g_dir_open(path, 0, NULL);
	const gchar *name;
	if (dir)
	{
		while ((name = g_dir_read_name(dir)))
		{
			gchar *child = g_build_filename(path, name, NULL);
			if (g_file_test(child, G_FILE_TEST_IS_DIR))
				remove_tree(child);
			else
				g_remove(child);
			g_free(child);
		}
		g_dir_close(dir);
	}
	g_rmdir(path);
}

static void save_solid(const gchar *path, guint32 rgba, gint size)
{
	GdkPixbuf *pix = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, size, size);
	GError *error = NULL;
	g_assert_nonnull(pix);
	gdk_pixbuf_fill(pix, rgba);
	g_assert_true(gdk_pixbuf_save(pix, path, "png", &error, NULL));
	g_assert_no_error(error);
	g_object_unref(pix);
}

static gchar *join2(const gchar *a, const gchar *b)
{
	return g_build_filename(a, b, NULL);
}

static void write_text(const gchar *path, const gchar *text)
{
	gboolean ok = g_file_set_contents(path, text, -1, NULL);

	g_assert_true(ok);
}

static void save_in(const gchar *dir, const gchar *name, guint32 rgba, gint size)
{
	gchar *path = join2(dir, name);

	save_solid(path, rgba, size);
	g_free(path);
}

static CacheFixture *fixture_new(void)
{
	CacheFixture *f = g_new0(CacheFixture, 1);
	struct { const gchar *name; guint32 rgba; } imgs1[] = {
		{ "a.png", 0xff0000ffu }, { "b.png", 0x00ff00ffu },
		{ "c.png", 0x0000ffffu }, { "d.png", 0xffffff00u },
	};
	f->old_user = g_strdup(g_getenv("XMMS_USER_DIR"));
	f->old_data = g_strdup(g_getenv("XMMS_DATA_DIR"));
	f->root = g_dir_make_tmp("cvr-cache-XXXXXX", NULL);
	g_assert_nonnull(f->root);
	f->user = join2(f->root, "user");
	f->data = join2(f->root, "data");
	f->assets = g_build_filename(f->data, "coverviewerxp", NULL);
	f->album1 = join2(f->root, "a1");
	f->album2 = join2(f->root, "a2");
	f->covers2 = join2(f->root, "c2");
	g_mkdir_with_parents(f->user, 0700);
	g_mkdir_with_parents(f->assets, 0700);
	g_mkdir_with_parents(f->album1, 0700);
	g_mkdir_with_parents(f->album2, 0700);
	g_mkdir_with_parents(f->covers2, 0700);
	g_setenv("XMMS_USER_DIR", f->user, TRUE);
	g_setenv("XMMS_DATA_DIR", f->data, TRUE);
	save_in(f->assets, "lyrics_yes.png", 0xff0000ffu, 16);
	save_in(f->assets, "lyrics_no.png", 0x00ff00ffu, 16);
	for (guint i = 0; i < G_N_ELEMENTS(imgs1); i++)
		save_in(f->album1, imgs1[i].name, imgs1[i].rgba, 64);
	f->track1 = join2(f->album1, "song.mp3");
	write_text(f->track1, "audio");
	save_in(f->album2, "song-z1.png", 0xff00ffffu, 64);
	save_in(f->album2, "song-z2.png", 0xffffffffu, 64);
	save_in(f->album2, "song-z3.png", 0xff8000ffu, 64);
	f->track2 = join2(f->album2, "tune.mp3");
	write_text(f->track2, "audio");
	save_in(f->covers2, "song-extra.png", 0x00ffffffu, 64);
	return f;
}

static void fixture_free(CacheFixture *f)
{
	if (!f)
		return;
	if (f->old_user)
		g_setenv("XMMS_USER_DIR", f->old_user, TRUE);
	else
		g_unsetenv("XMMS_USER_DIR");
	if (f->old_data)
		g_setenv("XMMS_DATA_DIR", f->old_data, TRUE);
	else
		g_unsetenv("XMMS_DATA_DIR");
	remove_tree(f->root);
	gchar **fields[] = { &f->root, &f->user, &f->data, &f->assets, &f->album1, &f->album2, &f->covers2, &f->track1, &f->track2, &f->old_user, &f->old_data };
	for (guint i = 0; i < G_N_ELEMENTS(fields); i++)
		g_free(*fields[i]);
	g_free(f);
}

static void replace_str(gchar **dst, const gchar *src)
{
	g_free(*dst);
	*dst = g_strdup(src);
}

static CvrState *cache_state_new(const CacheFixture *f)
{
	CvrState *st = cvr_state_new();
	st->cfg.slideshow = FALSE;
	st->cfg.show_buttons = FALSE;
	st->cfg.show_title = TRUE;
	st->cfg.show_index = TRUE;
	st->cfg.lyrics_enabled = TRUE;
	st->lyrics_visible = TRUE;
	replace_str(&st->cfg.cover_directory, f->album1);
	cvr_window_update_track(st, f->track1, "song");
	cvr_load_wait(st);
	g_assert_nonnull(st->covers);
	g_assert_cmpuint(st->covers->paths->len, ==, 4);
	return st;
}

static cairo_t *surface_cr_new(gint w, gint h)
{
	cairo_surface_t *surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
	cairo_t *cr = cairo_create(surface);
	cairo_surface_destroy(surface);
	return cr;
}

static void paint_now(CvrState *st, cairo_t *cr, gint w, gint h, gdouble phys_scale)
{
	cairo_save(cr);
	cairo_set_source_rgb(cr, 0, 0, 0);
	cairo_paint(cr);
	cairo_restore(cr);
	cvr_draw_paint_interior(st, cr, w, h, phys_scale);
	cairo_surface_flush(cairo_get_target(cr));
}

static guint32 pixel_at(cairo_t *cr, gint x, gint y)
{
	cairo_surface_t *surface = cairo_get_target(cr);
	guchar *data = cairo_image_surface_get_data(surface);
	gint stride = cairo_image_surface_get_stride(surface);
	return ((guint32 *) (data + y * stride))[x];
}

static guint32 thumb_pixel(cairo_t *cr, CvrState *st, gint cell, gint w, gint h)
{
	CvrLayout l;
	cvr_layout_compute(st, w, h, &l);
	g_assert_cmpuint(cell, <, l.index_count);
	return pixel_at(cr, l.index_rects[cell].x + 12, l.index_rects[cell].y + 12);
}

static guint32 icon_pixel(cairo_t *cr, CvrState *st, gint w, gint h)
{
	CvrLayout l;
	cvr_layout_compute(st, w, h, &l);
	return pixel_at(cr, l.lyrics_icon.x + 8, l.lyrics_icon.y + 8);
}

static void test_thumb_steady_draw(void)
{
	CacheFixture *f = fixture_new();
	CvrState *st = cache_state_new(f);
	cairo_t *cr = surface_cr_new(CW, CH);
	CvrDrawWork work;
	paint_now(st, cr, CW, CH, 1.0);
	work = cvr_draw_work_get();
	g_assert_cmpuint(work.image_loads, >, 0);
	cvr_draw_work_reset();
	for (gint i = 0; i < 5; i++)
	{
		paint_now(st, cr, CW, CH, 1.0);
		work = cvr_draw_work_get();
		g_assert_cmpuint(work.image_loads, ==, 0);
		g_assert_cmpuint(work.scale_ops, ==, 0);
		g_assert_cmpuint(work.blit_ops, >, 0);
	}
	g_assert_cmpuint(thumb_pixel(cr, st, 0, CW, CH), ==, 0xffff0000u);
	g_assert_cmpuint(icon_pixel(cr, st, CW, CH), ==, 0xffff0000u);
	cvr_window_toggle_lyrics(st);
	cvr_draw_work_reset();
	paint_now(st, cr, CW, CH, 1.0);
	work = cvr_draw_work_get();
	g_assert_cmpuint(work.image_loads, ==, 0);
	g_assert_cmpuint(icon_pixel(cr, st, CW, CH), ==, 0xff00ff00u);
	cvr_window_toggle_lyrics(st);
	cvr_draw_work_reset();
	paint_now(st, cr, CW, CH + 20, 1.0);
	work = cvr_draw_work_get();
	g_assert_cmpuint(work.image_loads, ==, 0);
	g_assert_cmpuint(work.scale_ops, >, 0);
	cvr_draw_work_reset();
	paint_now(st, cr, CW, CH + 20, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().scale_ops, ==, 0);
	cairo_destroy(cr);
	cvr_state_free(st);
	fixture_free(f);
}

static void test_lyrics_icon_cache_scale(void)
{
	CacheFixture *f = fixture_new();
	CvrState *st = cache_state_new(f);
	cairo_t *cr = surface_cr_new(CW, CH);
	st->cfg.show_index = FALSE;
	cvr_draw_work_reset();
	paint_now(st, cr, CW, CH, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().image_loads, ==, 2);
	g_assert_cmpuint(icon_pixel(cr, st, CW, CH), ==, 0xffff0000u);
	cvr_draw_work_reset();
	for (gint i = 0; i < 4; i++)
	{
		cvr_window_toggle_lyrics(st);
		paint_now(st, cr, CW, CH, 1.0);
	}
	g_assert_cmpuint(cvr_draw_work_get().image_loads, ==, 0);
	cvr_draw_work_reset();
	paint_now(st, cr, CW, CH, 2.0);
	g_assert_cmpuint(cvr_draw_work_get().image_loads, ==, 2);
	g_assert_cmpuint(icon_pixel(cr, st, CW, CH), ==, 0xffff0000u);
	cvr_draw_work_reset();
	paint_now(st, cr, CW, CH, 2.0);
	g_assert_cmpuint(cvr_draw_work_get().image_loads, ==, 0);
	cairo_destroy(cr);
	cvr_state_free(st);
	fixture_free(f);
}

static void test_thumb_selection_keeps_cache(void)
{
	CacheFixture *f = fixture_new();
	CvrState *st = cache_state_new(f);
	cairo_t *cr = surface_cr_new(CW, CH);
	CvrLayout l;
	CvrHit hit;
	guint before, cache_size;
	paint_now(st, cr, CW, CH, 1.0);
	before = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(before, ==, 4);
	for (gint step = 0; step < 4; step++)
	{
		if (step == 0)
			cvr_window_set_cover(st, 2);
		else if (step == 1)
			cvr_window_next_cover(st, 1);
		else if (step == 2)
			cvr_window_next_cover(st, -1);
		else
		{
			st->cfg.slideshow = TRUE;
			cvr_window_next_cover(st, 1);
		}
		cvr_load_wait(st);
		cvr_draw_work_reset();
		paint_now(st, cr, CW, CH, 1.0);
		g_assert_cmpuint(cvr_draw_work_get().image_loads, ==, 0);
		cache_size = g_hash_table_size(st->thumb_cache);
		g_assert_cmpuint(cache_size, ==, before);
	}
	cvr_layout_compute(st, CW, CH, &l);
	hit = cvr_draw_hit(st, l.index_rects[3].x + 5, l.index_rects[3].y + 5, CW, CH);
	g_assert_cmpint(hit.kind, ==, CVR_HIT_INDEX);
	cvr_window_set_cover(st, hit.index);
	cvr_load_wait(st);
	cvr_draw_work_reset();
	paint_now(st, cr, CW, CH, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().image_loads, ==, 0);
	cache_size = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(cache_size, ==, before);
	cairo_destroy(cr);
	cvr_state_free(st);
	fixture_free(f);
}

static void test_thumb_invalidate_track(void)
{
	CacheFixture *f = fixture_new();
	CvrState *st = cache_state_new(f);
	cairo_t *cr = surface_cr_new(CW, CH);
	gchar *path_a = g_strdup(g_ptr_array_index(st->covers->paths, 0));
	paint_now(st, cr, CW, CH, 1.0);
	save_solid(path_a, 0xff00ffffu, 64);
	cvr_draw_work_reset();
	paint_now(st, cr, CW, CH, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().image_loads, ==, 0);
	g_assert_cmpuint(thumb_pixel(cr, st, 0, CW, CH), ==, 0xffff0000u);
	cvr_window_update_track(st, f->track2, "tune");
	cvr_load_wait(st);
	cvr_draw_work_reset();
	paint_now(st, cr, CW, CH, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().image_loads, >, 0);
	g_assert_cmpuint(thumb_pixel(cr, st, 0, CW, CH), ==, 0xffff00ffu);
	cvr_window_update_track(st, f->track1, "song");
	cvr_load_wait(st);
	cvr_draw_work_reset();
	paint_now(st, cr, CW, CH, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().image_loads, >, 0);
	g_assert_cmpuint(thumb_pixel(cr, st, 0, CW, CH), ==, 0xffff00ffu);
	g_free(path_a);
	cairo_destroy(cr);
	cvr_state_free(st);
	fixture_free(f);
}

static void test_thumb_invalidate_config(void)
{
	CacheFixture *f = fixture_new();
	CvrState *st = cache_state_new(f);
	cairo_t *cr = surface_cr_new(CW, CH);
	gchar *path_a = g_strdup(g_ptr_array_index(st->covers->paths, 0));
	paint_now(st, cr, CW, CH, 1.0);
	save_solid(path_a, 0xff00ffffu, 64);
	replace_str(&st->cfg.cover_directory, f->covers2);
	cvr_window_apply_config(st);
	cvr_load_wait(st);
	cvr_draw_work_reset();
	paint_now(st, cr, CW, CH, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().image_loads, >, 0);
	g_assert_cmpuint(thumb_pixel(cr, st, 0, CW, CH), ==, 0xffff00ffu);
	g_free(path_a);
	cairo_destroy(cr);
	cvr_state_free(st);
	fixture_free(f);
}

static void test_thumb_invalidate_manager(void)
{
	CacheFixture *f = fixture_new();
	CvrState *st = cache_state_new(f);
	cairo_t *cr = surface_cr_new(CW, CH);
	gchar *added = join2(f->album1, "e-added.png");
	gchar *path_a = g_strdup(g_ptr_array_index(st->covers->paths, 0));
	paint_now(st, cr, CW, CH, 1.0);
	save_solid(path_a, 0xff00ffffu, 64);
	save_solid(added, 0xff8000ffu, 64);
	cvr_window_refresh_covers(st);
	cvr_load_wait(st);
	g_assert_cmpuint(st->covers->paths->len, ==, 5);
	cvr_draw_work_reset();
	paint_now(st, cr, CW, CH, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().image_loads, >, 0);
	g_assert_cmpuint(thumb_pixel(cr, st, 0, CW, CH), ==, 0xffff00ffu);
	g_assert_cmpuint(thumb_pixel(cr, st, 4, CW, CH), ==, 0xffff8000u);
	cvr_draw_work_reset();
	paint_now(st, cr, CW, CH, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().image_loads, ==, 0);
	g_assert_true(g_remove(added) == 0);
	cvr_window_refresh_covers(st);
	cvr_load_wait(st);
	g_assert_cmpuint(st->covers->paths->len, ==, 4);
	cvr_draw_work_reset();
	paint_now(st, cr, CW, CH, 1.0);
	g_assert_cmpuint(thumb_pixel(cr, st, 0, CW, CH), ==, 0xffff00ffu);
	g_free(added);
	g_free(path_a);
	cairo_destroy(cr);
	cvr_state_free(st);
	fixture_free(f);
}

static gboolean cache_has_width(GHashTable *table, gint width)
{
	GHashTableIter iter;
	gpointer value;
	g_hash_table_iter_init(&iter, table);
	while (g_hash_table_iter_next(&iter, NULL, &value))
	{
		if (value && gdk_pixbuf_get_width(value) == width)
			return TRUE;
	}
	return FALSE;
}

static void test_thumb_negative_and_bound(void)
{
	CacheFixture *f = fixture_new();
	CvrState *st = cache_state_new(f);
	cairo_t *cr = surface_cr_new(700, CH);
	gchar *broken = join2(f->album1, "z-broken.png");
	static const gdouble scales[] = {
		0.5, 0.75, 1.0, 1.25, 1.5, 1.75, 2.0, 2.25, 2.5, 2.75, 3.0, 3.5
	};
	write_text(broken, "garbage");
	cvr_window_refresh_covers(st);
	cvr_load_wait(st);
	g_assert_cmpuint(st->covers->paths->len, ==, 5);
	paint_now(st, cr, 700, CH, 1.0);
	cvr_draw_work_reset();
	for (gint i = 0; i < 4; i++)
		paint_now(st, cr, 700, CH, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().image_loads, ==, 0);
	save_solid(broken, 0x00ffffffu, 64);
	cvr_window_refresh_covers(st);
	cvr_load_wait(st);
	cvr_draw_work_reset();
	paint_now(st, cr, 700, CH, 1.0);
	g_assert_cmpuint(cvr_draw_work_get().image_loads, >, 0);
	g_assert_cmpuint(thumb_pixel(cr, st, 4, 700, CH), ==, 0xff00ffffu);
	cvr_window_refresh_covers(st);
	cvr_load_wait(st);
	for (gint i = 0; i < 11; i++)
	{
		gchar *name = g_strdup_printf("missing-%d.png", i);
		gchar *path = join2(f->album1, name);
		g_ptr_array_add(st->covers->paths, path);
		g_free(name);
	}
	for (guint i = 0; i < G_N_ELEMENTS(scales); i++)
	{
		guint cache_size;

		paint_now(st, cr, 700, CH, scales[i]);
		cache_size = g_hash_table_size(st->thumb_cache);
		g_assert_cmpuint(cache_size, <=, 128);
	}
	cvr_window_refresh_covers(st);
	cvr_load_wait(st);
	paint_now(st, cr, 700, CH, 1.0);
	guint count_1x = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(count_1x, >, 0);
	g_assert_true(cache_has_width(st->thumb_cache, 30));
	cvr_draw_work_reset();
	paint_now(st, cr, 700, CH, 2.0);
	g_assert_cmpuint(cvr_draw_work_get().image_loads, >, 0);
	guint count_2x = g_hash_table_size(st->thumb_cache);
	g_assert_cmpuint(count_2x, ==, count_1x * 2);
	g_assert_true(cache_has_width(st->thumb_cache, 60));
	g_free(broken);
	cairo_destroy(cr);
	cvr_state_free(st);
	fixture_free(f);
}

void cvr_add_cache_tests(void)
{
	g_test_add_func("/coverviewerxp/thumbnail-cache-steady-draw", test_thumb_steady_draw);
	g_test_add_func("/coverviewerxp/lyrics-icon-cache-scale", test_lyrics_icon_cache_scale);
	g_test_add_func("/coverviewerxp/thumbnail-cache-selection", test_thumb_selection_keeps_cache);
	g_test_add_func("/coverviewerxp/thumbnail-cache-invalidate-track", test_thumb_invalidate_track);
	g_test_add_func("/coverviewerxp/thumbnail-cache-invalidate-config", test_thumb_invalidate_config);
	g_test_add_func("/coverviewerxp/thumbnail-cache-invalidate-manager", test_thumb_invalidate_manager);
	g_test_add_func("/coverviewerxp/thumbnail-cache-negative-bound", test_thumb_negative_and_bound);
}
