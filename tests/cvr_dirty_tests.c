/* Dirty-area geometry and redraw routing tests for CoverViewerXP.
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

#include "General/coverviewerxp/cvr_dirty.h"
#include "General/coverviewerxp/cvr_draw.h"
#include "General/coverviewerxp/cvr_thumb.h"
#include "General/coverviewerxp/cvr_resize.h"
#include "xmms/widget.h"
#include "xmms/skinnedwin.h"
#include "xmms/vis.h"
#include "xmms/main.h"
#include "General/coverviewerxp/cvr_title.h"
#include "General/coverviewerxp/cvr_ui.h"
#include "cvr_draw_tests.h"
#include "cvr_draw_work.h"
#include "cvr_stub_skin.h"

#define W 300
#define H 300

#include "cvr_dirty_fixture.h"

void cvr_add_clip_tests(void);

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

static void save_solid(const gchar *path, guint32 rgba)
{
	GdkPixbuf *pix = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 64, 64);
	GError *error = NULL;

	g_assert_nonnull(pix);
	gdk_pixbuf_fill(pix, rgba);
	g_assert_true(gdk_pixbuf_save(pix, path, "png", &error, NULL));
	g_assert_no_error(error);
	g_object_unref(pix);
}

DirtyFixture *dirty_fixture_new(void)
{
	DirtyFixture *f = g_new0(DirtyFixture, 1);
	gchar *path, *name;
	guint i;

	f->old_user = g_strdup(g_getenv("XMMS_USER_DIR"));
	f->old_data = g_strdup(g_getenv("XMMS_DATA_DIR"));
	f->root = g_dir_make_tmp("cvr-dirty-XXXXXX", NULL);
	g_assert_nonnull(f->root);
	f->user = g_build_filename(f->root, "user", NULL);
	f->data = g_build_filename(f->root, "data", NULL);
	f->assets = g_build_filename(f->data, "coverviewerxp", NULL);
	f->album = g_build_filename(f->root, "album", NULL);
	g_mkdir_with_parents(f->user, 0700);
	g_mkdir_with_parents(f->assets, 0700);
	g_mkdir_with_parents(f->album, 0700);
	g_setenv("XMMS_USER_DIR", f->user, TRUE);
	g_setenv("XMMS_DATA_DIR", f->data, TRUE);
	path = g_build_filename(f->assets, "lyrics_yes.png", NULL);
	save_solid(path, 0xff00ffffu);
	g_free(path);
	path = g_build_filename(f->assets, "lyrics_no.png", NULL);
	save_solid(path, 0xffff00ffu);
	g_free(path);
	for (i = 0; i < 3; i++)
	{
		name = g_strdup_printf("c%u.png", i);
		path = g_build_filename(f->album, name, NULL);
		g_free(name);
		save_solid(path, 0xff8040ffu + (i << 8));
		g_free(path);
	}
	f->track = g_build_filename(f->album, "track.mp3", NULL);
	{
		gboolean ok = g_file_set_contents(f->track, "audio", -1, NULL);

		g_assert_true(ok);
	}
	cvr_stub_skin_set(TRUE);
	return f;
}

void dirty_fixture_free(DirtyFixture *f)
{
	if (!f)
		return;
	skin->pledit.def_pixmap = NULL;
	if (f->old_user)
		g_setenv("XMMS_USER_DIR", f->old_user, TRUE);
	else
		g_unsetenv("XMMS_USER_DIR");
	if (f->old_data)
		g_setenv("XMMS_DATA_DIR", f->old_data, TRUE);
	else
		g_unsetenv("XMMS_DATA_DIR");
	remove_tree(f->root);
	g_free(f->root); g_free(f->user); g_free(f->data); g_free(f->assets);
	g_free(f->album); g_free(f->track);
	g_free(f->old_user); g_free(f->old_data);
	g_free(f);
}

CvrState *dirty_state_new(DirtyFixture *f)
{
	CvrState *st = cvr_state_new();

	st->cfg.skinned = TRUE; st->cfg.slideshow = FALSE;
	st->cfg.show_buttons = FALSE; st->cfg.show_title = TRUE;
	st->cfg.show_index = TRUE; st->cfg.lyrics_enabled = TRUE;
	cfg.doublesize = 0; st->lyrics_visible = TRUE;
	st->cfg.window_width = 300; st->cfg.window_height = 230;
	g_free(st->cfg.cover_directory);
	st->cfg.cover_directory = g_strdup(f->album);
	cvr_window_update_track(st, f->track, "Dirty Song");
	g_free(st->current_file);
	st->current_file = g_strdup(f->track);
	g_assert_nonnull(st->covers);
	g_assert_cmpuint(st->covers->paths->len, ==, 3);
	st->area = (GtkWidget *) st;
	cvr_stub_set_title("A Very Long Track Title That Must Scroll Past The Band");
	return st;
}

void dirty_state_free(CvrState *st)
{
	cvr_resize_cancel(st);
	cfg.doublesize = 0;
	cvr_draw_work_set_widget_size(0, 0);
	cvr_test_remote_set_track(NULL, 0, 0);
	cvr_test_remote_set_time(0, FALSE); cvr_test_remote_set_shuffle_repeat(FALSE, FALSE);
	st->window = NULL;
	st->area = NULL;
	cvr_state_free(st);
}

static CvrLrc *timed_lrc_new(gint count)
{
	GString *s = g_string_new(NULL);
	CvrLrc *lrc;
	gint i;

	for (i = 0; i < count; i++)
		g_string_append_printf(s, "[00:%02d.00]Lyric line %d\n", i, i);
	lrc = cvr_lrc_parse(s->str);
	g_string_free(s, TRUE);
	return lrc;
}

static void assert_no_overlap(const GdkRectangle *a, const GdkRectangle *b)
{
	GdkRectangle inter;

	g_assert_false(gdk_rectangle_intersect(a, b, &inter));
}

static void assert_rect_eq(const GdkRectangle *a, const GdkRectangle *b)
{
	g_assert_cmpint(a->x, ==, b->x);
	g_assert_cmpint(a->y, ==, b->y);
	g_assert_cmpint(a->width, ==, b->width);
	g_assert_cmpint(a->height, ==, b->height);
}

static void test_title_dirty_geometry(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	CvrLayout l;
	GdkRectangle r, cover, index;
	gboolean flags[2] = { FALSE, TRUE };
	guint li, ii;

	for (li = 0; li < 2; li++)
		for (ii = 0; ii < 2; ii++)
		{
			st->cfg.lyrics_enabled = flags[li];
			st->lyrics_visible = flags[li];
			st->cfg.show_index = flags[ii];
			st->cfg.show_title = TRUE;
			cvr_layout_compute(st, W, H, &l);
			g_assert_true(cvr_title_dirty_rect(&l, W, &r));
			g_assert_cmpint(r.x, ==, l.frame_left);
			g_assert_cmpint(r.y, ==, l.frame_top);
			g_assert_cmpint(r.width, ==, W - l.frame_left - l.frame_right);
			g_assert_cmpint(r.height, ==, l.title_h);
			cover = (GdkRectangle){ l.cover_x, l.cover_y, l.cover_w, l.cover_h };
			assert_no_overlap(&r, &cover);
			if (l.index_h)
			{
				index = (GdkRectangle){ l.cover_x, l.index_y, l.cover_w + l.lyrics_w, l.index_h };
				assert_no_overlap(&r, &index);
			}
		}
	st->cfg.show_title = FALSE;
	cvr_layout_compute(st, W, H, &l);
	g_assert_false(cvr_title_dirty_rect(&l, W, &r));
	st->cfg.skinned = FALSE;
	st->cfg.show_title = TRUE;
	cvr_layout_compute(st, W, H, &l);
	g_assert_true(cvr_title_dirty_rect(&l, W, &r));
	g_assert_cmpint(r.x, ==, 0);
	g_assert_cmpint(r.y, ==, 0);
	g_assert_cmpint(r.width, ==, W);
	g_assert_cmpint(r.height, ==, CVR_TITLE_H);

	dirty_state_free(st);
	dirty_fixture_free(f);
}

static void test_lyric_dirty_geometry(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	CvrLayout l;
	GdkRectangle r0, r1, change, pane, index_r, sr = { 13, 21, 30, 11 }, wr;
	gint line_h = 20, visible, i;

	cvr_lrc_free(st->lrc);
	st->lrc = timed_lrc_new(40);
	for (i = 0; i < 2; i++)
	{
		st->cfg.show_index = i == 0;
		st->lyrics_visible = TRUE;
		cvr_layout_compute(st, 400, 260, &l);
		visible = cvr_lyric_visible_rows(&l, line_h);
		g_assert_cmpint(visible, >, 4);
		g_assert_true(cvr_lyric_row_rect(&l, 40, 3, 3, line_h, &r0));
		g_assert_true(cvr_lyric_row_rect(&l, 40, 3, 4, line_h, &r1));
		g_assert_cmpint(r0.x, ==, l.lyrics_x);
		g_assert_cmpint(r0.y, ==, l.body_y + 3);
		g_assert_cmpint(r0.width, ==, l.lyrics_w);
		g_assert_cmpint(r0.height, ==, line_h);
		g_assert_cmpint(r1.y, ==, r0.y + line_h);
		assert_no_overlap(&r0, &r1);
		pane = (GdkRectangle){ l.cover_x, l.cover_y, l.cover_w, l.cover_h };
		assert_no_overlap(&r0, &pane);
		if (l.index_h)
		{
			index_r = (GdkRectangle){ l.cover_x, l.index_y, l.cover_w + l.lyrics_w, l.index_h };
			assert_no_overlap(&r0, &index_r);
		}
		g_assert_false(cvr_lyric_row_rect(&l, 40, 3, 2, line_h, &r1));
		g_assert_false(cvr_lyric_row_rect(&l, 40, 3, 3 + visible, line_h, &r1));
		g_assert_false(cvr_lyric_row_rect(&l, 40, 3, 40, line_h, &r1));
		st->lyrics_scroll = 3;
		st->active_line = 5;
		g_assert_true(cvr_lyric_change_dirty_rect(st, &l, 400, TRUE, 4, 3, line_h, &change));
		g_assert_true(cvr_lyric_row_rect(&l, 40, 3, 4, line_h, &r0));
		g_assert_true(cvr_lyric_row_rect(&l, 40, 3, 5, line_h, &r1));
		g_assert_cmpint(change.x, ==, l.lyrics_x);
		g_assert_cmpint(change.width, ==, l.lyrics_w);
		g_assert_cmpint(change.y, <=, r0.y);
		g_assert_cmpint(change.y + change.height, >=, r1.y + r1.height);
		st->lyrics_scroll = 2;
		g_assert_true(cvr_lyric_change_dirty_rect(st, &l, 400, TRUE, 5, 3, line_h, &change));
		pane = (GdkRectangle){ l.lyrics_x, l.body_y, l.lyrics_w, l.body_h };
		g_assert_cmpint(change.x, <=, pane.x);
		g_assert_cmpint(change.y, <=, pane.y);
		g_assert_cmpint(change.x + change.width, >=, pane.x + pane.width);
		g_assert_cmpint(change.y + change.height, >=, pane.y + pane.height);
		pane = (GdkRectangle){ l.cover_x, l.cover_y, l.cover_w, l.cover_h };
		assert_no_overlap(&change, &pane);
	}
	st->lyrics_visible = FALSE;
	cvr_layout_compute(st, 400, 260, &l);
	g_assert_false(cvr_lyric_row_rect(&l, 40, 0, 0, line_h, &r0));

	cvr_dirty_rect_to_widget(&sr, 1.25, &wr);
	g_assert_cmpint(wr.x, ==, 16);
	g_assert_cmpint(wr.y, ==, 26);
	g_assert_cmpint(wr.x + wr.width, >=, (gint) (43 * 1.25));
	g_assert_cmpint(wr.y + wr.height, >=, (gint) (32 * 1.25));

	cvr_lrc_free(st->lrc);
	st->lrc = NULL;
	dirty_state_free(st);
	dirty_fixture_free(f);
}

static void test_title_tick_queues_title_band(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	CvrLayout l;
	GdkRectangle sr, wr;
	gdouble lscale;

	st->cfg.show_index = TRUE;
	cfg.doublesize = 1;
	lscale = cvr_window_lscale(st);
	cvr_draw_work_set_widget_size(600, 460);
	cvr_layout_compute(st, 300, 230, &l);
	cvr_draw_work_reset();
	cvr_window_tick(st);
	g_assert_true(st->title_scroll > 0);
	g_assert_cmpuint(cvr_draw_work_get().full_draws, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().area_draws, ==, 1);
	g_assert_true(cvr_title_dirty_rect(&l, 300, &sr));
	cvr_dirty_rect_to_widget(&sr, lscale, &wr);
	assert_rect_eq(cvr_draw_work_area(0), &wr);

	dirty_state_free(st);
	dirty_fixture_free(f);
}

static void test_lyric_tick_queues_changed_rows(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);
	CvrLayout l;
	GdkRectangle sr, cover, index_r;
	gint line_h;

	st->session = 7;
	st->lyrics_visible = TRUE;
	st->cfg.lyrics_enabled = TRUE;
	st->cfg.show_index = TRUE;
	st->lrc = timed_lrc_new(15);
	st->active_line = 0;
	st->lyrics_scroll = 0;
	st->playing = FALSE;
	cvr_test_remote_set_track(st->current_file, 1, 0);
	cvr_test_remote_set_time(1000, FALSE);
	cvr_test_remote_set_shuffle_repeat(st->shuffle, st->repeat);
	cvr_stub_set_title("Short");
	cvr_draw_work_set_widget_size(W, H);
	cvr_layout_compute(st, W, H, &l);
	line_h = cvr_lyric_line_height(st->cfg.font);

	cvr_draw_work_reset();
	cvr_window_tick(st);
	g_assert_cmpint(st->active_line, ==, 1);
	g_assert_cmpint(st->lyrics_scroll, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().full_draws, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().area_draws, ==, 1);
	g_assert_true(cvr_lyric_change_dirty_rect(st, &l, W, TRUE, 0, 0, line_h, &sr));
	assert_rect_eq(cvr_draw_work_area(0), &sr);
	cover = (GdkRectangle){ l.cover_x, l.cover_y, l.cover_w, l.cover_h };
	index_r = (GdkRectangle){ l.cover_x, l.index_y, l.cover_w + l.lyrics_w, l.index_h };
	assert_no_overlap(cvr_draw_work_area(0), &cover);
	assert_no_overlap(cvr_draw_work_area(0), &index_r);

	st->lyrics_scroll = 6;
	st->active_line = 6;
	cvr_test_remote_set_time(2000, FALSE);
	cvr_draw_work_reset();
	cvr_window_tick(st);
	g_assert_cmpint(st->active_line, ==, 2);
	g_assert_cmpint(st->lyrics_scroll, ==, 2);
	g_assert_cmpuint(cvr_draw_work_get().full_draws, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().area_draws, ==, 1);
	assert_no_overlap(cvr_draw_work_area(0), &cover);
	assert_no_overlap(cvr_draw_work_area(0), &index_r);

	cvr_stub_set_title("A Very Long Track Title That Must Scroll Past The Band");
	st->active_line = 1;
	cvr_test_remote_set_time(3000, FALSE);
	cvr_draw_work_reset();
	cvr_window_tick(st);
	g_assert_cmpuint(cvr_draw_work_get().full_draws, ==, 0);
	g_assert_cmpuint(cvr_draw_work_get().area_draws, ==, 2);
	assert_no_overlap(cvr_draw_work_area(0), &cover);
	assert_no_overlap(cvr_draw_work_area(1), &cover);
	assert_no_overlap(cvr_draw_work_area(0), &index_r);
	assert_no_overlap(cvr_draw_work_area(1), &index_r);

	{
		cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, W, H);
		cairo_t *cr = cairo_create(surf);
		gpointer saved_thumbs, saved_chrome, saved_cover;

		cvr_draw_paint(st, cr, W, H);
		saved_thumbs = st->thumb_cache; saved_chrome = st->chrome_cache; saved_cover = st->scaled_cover;
		cvr_window_tick(st);
		g_assert_true(saved_thumbs == st->thumb_cache && saved_chrome == st->chrome_cache && saved_cover == st->scaled_cover);
		cairo_destroy(cr);
		cairo_surface_destroy(surf);
	}

	cvr_lrc_free(st->lrc);
	st->lrc = NULL;
	st->session = -1;
	dirty_state_free(st);
	dirty_fixture_free(f);
}

static void expect_full_only(void)
{
	g_assert_cmpuint(cvr_draw_work_get().full_draws, >, 0);
	g_assert_cmpuint(cvr_draw_work_get().area_draws, ==, 0);
}

static void test_structural_changes_queue_full_redraw(void)
{
	DirtyFixture *f = dirty_fixture_new();
	CvrState *st = dirty_state_new(f);

	cvr_draw_work_set_widget_size(600, 460);

	cvr_draw_work_reset();
	cvr_window_size_tick(st->area, NULL, st);
	cvr_draw_work_reset();
	cvr_draw_work_set_widget_size(640, 480);
	cvr_window_size_tick(st->area, NULL, st);
	g_assert_cmpuint(cvr_draw_work_get().full_draws, >, 0);
	cvr_resize_cancel(st);
	cfg.doublesize = 0;
	cvr_draw_work_set_widget_size(0, 0);

	st->window = (GtkWidget *) st;
	st->last_skin_id = skin_get_id();
	st->last_skin_scale = cvr_window_skin_scale(st);
	cvr_stub_skin_reset();
	cvr_draw_work_reset();
	cvr_window_tick(st);
	expect_full_only();

	st->last_skin_id = skin_get_id();
	cfg.doublesize = 1;
	cvr_draw_work_reset();
	cvr_window_tick(st);
	expect_full_only();
	cfg.doublesize = 0;
	st->window = NULL;

	cvr_draw_work_reset();
	cvr_window_set_cover(st, 1);
	expect_full_only();
	cvr_draw_work_reset();
	cvr_window_reload_cover(st);
	expect_full_only();

	cvr_draw_work_reset();
	cvr_window_toggle_lyrics(st);
	expect_full_only();

	st->cfg.show_title = FALSE;
	cvr_draw_work_reset();
	cvr_window_apply_config(st);
	expect_full_only();
	st->cfg.show_title = TRUE;
	st->cfg.show_index = FALSE;
	cvr_draw_work_reset();
	cvr_window_apply_config(st);
	expect_full_only();
	st->cfg.show_index = TRUE;

	cvr_draw_work_reset();
	cvr_window_refresh_covers(st);
	expect_full_only();
	cvr_draw_work_reset();
	cvr_window_update_track(st, st->current_file, "renamed track");
	expect_full_only();

	dirty_state_free(st);
	dirty_fixture_free(f);
}

void cvr_add_dirty_tests(void)
{
	g_test_add_func("/coverviewerxp/dirty-title-geometry", test_title_dirty_geometry);
	g_test_add_func("/coverviewerxp/dirty-lyric-geometry", test_lyric_dirty_geometry);
	g_test_add_func("/coverviewerxp/dirty-title-tick-area", test_title_tick_queues_title_band);
	g_test_add_func("/coverviewerxp/dirty-lyric-tick-area", test_lyric_tick_queues_changed_rows);
	g_test_add_func("/coverviewerxp/dirty-structural-full-redraw", test_structural_changes_queue_full_redraw);
	cvr_add_clip_tests();
}
