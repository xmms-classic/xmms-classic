#ifndef CVR_CHROME_FIXTURE_H
#define CVR_CHROME_FIXTURE_H

#include <glib.h>
#include <glib/gstdio.h>
#include <cairo.h>
#include <gdk-pixbuf/gdk-pixbuf.h>

#include "General/coverviewerxp/cvr_cache.h"
#include "General/coverviewerxp/cvr_controls.h"
#include "General/coverviewerxp/cvr_draw.h"
#include "General/coverviewerxp/cvr_frame.h"
#include "General/coverviewerxp/cvr_scale.h"
#include "General/coverviewerxp/cvr_title.h"
#include "General/coverviewerxp/cvr_ui.h"
#include "xmms/widget.h"
#include "xmms/skinnedwin.h"
#include "xmms/vis.h"
#include "xmms/main.h"
#include "cvr_draw_work.h"
#include "cvr_stub_skin.h"

#include "xmms/skin.h"

/* Extract at 1:1 so fractional scaling cannot sample pledit separators. */
static void paint_tile(cairo_t *cr, gint sx, gint sy, gint tw, gint th,
		       gint x, gint y, gint width, gint height)
{
	cairo_surface_t *tile = cairo_image_surface_create(
		CAIRO_FORMAT_ARGB32, tw, th);
	cairo_t *tc = cairo_create(tile);

	skin_draw_pixmap(tc, SKIN_PLEDIT, sx, sy, 0, 0, tw, th);
	cairo_destroy(tc);
	cairo_set_source_surface(cr, tile, x, y);
	cairo_surface_destroy(tile);
	cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_REPEAT);
	cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
	cairo_rectangle(cr, x, y, width, height);
	cairo_fill(cr);
}

static void cvr_frame_paint(cairo_t *cr, gint width, gint height)
{
	const gint left = CVR_FRAME_LEFT, right = CVR_FRAME_RIGHT;
	const gint end = width - right, bottom = height - 38;

	cairo_save(cr);
	cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
	paint_tile(cr, 0, 0, 25, 20, 0, 0, 25, 20);
	paint_tile(cr, 127, 0, 25, 20, 25, 0, width - 50, 20);
	paint_tile(cr, 153, 0, 25, 20, width - 25, 0, 25, 20);
	paint_tile(cr, 0, 42, left, 29, 0, 20, left, bottom - 20);
	paint_tile(cr, 32, 42, right, 29, end, 20, right, bottom - 20);
	/* Keep the bevel at the tile edge, clear of decorative artwork. */
	paint_tile(cr, 0, 72, left, 38, 0, bottom, left, 38);
	paint_tile(cr, 179, 0, 2, 38, left, bottom, end - left, 38);
	paint_tile(cr, 257, 72, right, 38, end, bottom, right, 38);
	cairo_restore(cr);
}


typedef struct
{
	gchar *root;
	gchar *user;
	gchar *data;
	gchar *assets;
	gchar *album;
	gchar *track;
	gchar *old_user;
	gchar *old_data;
	cairo_surface_t *atlas;
} ChromeFixture;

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
	{
		gboolean ok = gdk_pixbuf_save(pix, path, "png", &error, NULL);

		g_assert_true(ok);
	}
	g_assert_no_error(error);
	g_object_unref(pix);
}

static void fill_atlas(cairo_surface_t *atlas, guint base)
{
	cairo_t *cr = cairo_create(atlas);

	cairo_set_source_rgb(cr, 0.2 + base * 0.1, 0.3, 0.4);
	cairo_paint(cr);
	cairo_set_source_rgb(cr, 0.1, 0.8, 0.2 + base * 0.1);
	cairo_rectangle(cr, 0, 42, 11, 29);
	cairo_rectangle(cr, 32, 42, 19, 29);
	cairo_rectangle(cr, 0, 72, 11, 38);
	cairo_rectangle(cr, 179, 0, 2, 38);
	cairo_rectangle(cr, 257, 72, 19, 38);
	cairo_fill(cr);
	cairo_set_source_rgb(cr, 0.9, 0.5, 0.1);
	cairo_rectangle(cr, 0, 0, 25, 20);
	cairo_rectangle(cr, 127, 0, 25, 20);
	cairo_rectangle(cr, 153, 0, 25, 20);
	cairo_fill(cr);
	cairo_destroy(cr);
}

static ChromeFixture *chrome_fixture_new(void)
{
	ChromeFixture *f = g_new0(ChromeFixture, 1);
	gchar *path;

	f->old_user = g_strdup(g_getenv("XMMS_USER_DIR"));
	f->old_data = g_strdup(g_getenv("XMMS_DATA_DIR"));
	f->root = g_dir_make_tmp("cvr-chrome-XXXXXX", NULL);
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
	save_solid(path, 0xff0000ffu, 16);
	g_free(path);
	path = g_build_filename(f->assets, "lyrics_no.png", NULL);
	save_solid(path, 0x00ff00ffu, 16);
	g_free(path);

	{
		const struct { const gchar *name; guint32 rgba; } imgs[] = {
			{ "a.png", 0xff0000ffu }, { "b.png", 0x00ff00ffu },
			{ "c.png", 0x0000ffffu }, { "d.png", 0xffffff00u },
		};

		for (guint i = 0; i < G_N_ELEMENTS(imgs); i++)
		{
			path = g_build_filename(f->album, imgs[i].name, NULL);
			save_solid(path, imgs[i].rgba, 64);
			g_free(path);
		}
	}
	f->track = g_build_filename(f->album, "song.mp3", NULL);
	{
		gboolean ok = g_file_set_contents(f->track, "audio", -1, NULL);

		g_assert_true(ok);
	}

	f->atlas = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 280, 190);
	fill_atlas(f->atlas, 0);
	cvr_stub_skin_set(TRUE);
	skin->pledit.def_pixmap = f->atlas;
	return f;
}

static void chrome_fixture_free(ChromeFixture *f)
{
	if (!f)
		return;
	skin->pledit.def_pixmap = NULL;
	cairo_surface_destroy(f->atlas);
	if (f->old_user)
		g_setenv("XMMS_USER_DIR", f->old_user, TRUE);
	else
		g_unsetenv("XMMS_USER_DIR");
	if (f->old_data)
		g_setenv("XMMS_DATA_DIR", f->old_data, TRUE);
	else
		g_unsetenv("XMMS_DATA_DIR");
	remove_tree(f->root);
	g_free(f->root);
	g_free(f->user);
	g_free(f->data);
	g_free(f->assets);
	g_free(f->album);
	g_free(f->track);
	g_free(f->old_user);
	g_free(f->old_data);
	g_free(f);
}

static CvrState *chrome_state_new(const ChromeFixture *f)
{
	CvrState *st = cvr_state_new();

	st->cfg.skinned = TRUE;
	st->cfg.slideshow = FALSE;
	st->cfg.show_buttons = TRUE;
	st->cfg.show_title = TRUE;
	st->cfg.show_index = TRUE;
	st->cfg.lyrics_enabled = TRUE;
	st->lyrics_visible = FALSE;
	g_free(st->cfg.cover_directory);
	st->cfg.cover_directory = g_strdup(f->album);
	cvr_window_update_track(st, f->track, "song");
	g_assert_nonnull(st->covers);
	g_assert_cmpuint(st->covers->paths->len, ==, 4);
	return st;
}

static cairo_surface_t *target_new(gint w, gint h)
{
	cairo_surface_t *s = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
	cairo_t *cr = cairo_create(s);

	cairo_set_source_rgb(cr, 1.0, 0.0, 1.0);
	cairo_paint(cr);
	cairo_destroy(cr);
	cairo_surface_flush(s);
	return s;
}

static void paint_scaled(cairo_surface_t *out, CvrState *st, gint ww, gint wh,
			 gdouble lscale, gdouble phys)
{
	cairo_t *cr = cairo_create(out);

	cvr_draw_paint_scaled(st, cr, ww, wh, lscale, phys);
	cairo_destroy(cr);
	cairo_surface_flush(out);
}

static void paint_plain(cairo_surface_t *out, CvrState *st, gint w, gint h)
{
	cairo_t *cr = cairo_create(out);

	cvr_draw_paint(st, cr, w, h);
	cairo_destroy(cr);
	cairo_surface_flush(out);
}

static void paint_legacy_chrome(CvrState *st, cairo_t *cr, gint w, gint h)
{
	CvrLayout l;
	GdkRGBA bg, panel, fg, hi;
	gboolean skinned;

	cvr_layout_compute(st, w, h, &l);
	cvr_draw_theme(st, &skinned, &bg, &panel, &fg, &hi);
	gdk_cairo_set_source_rgba(cr, &bg);
	cairo_paint(cr);
	if (skinned)
	{
		cvr_frame_paint(cr, w, h);
		cvr_controls_paint(st, cr, w, h, &l);
	}
}

static void assert_target_matches_reference(CvrState *st,
					    cairo_surface_t *actual,
					    gint w, gint h, gdouble lscale,
					    gdouble phys)
{
	cairo_surface_t *ref = target_new(w, h);
	cairo_t *cr = cairo_create(ref);

	if (lscale == 1.0 && phys == 1.0)
	{
		paint_legacy_chrome(st, cr, w, h);
		cvr_draw_paint_interior(st, cr, w, h, 1.0);
	}
	else
	{
		gint sw, sh;
		cairo_surface_t *chrome;
		cairo_t *ccr;

		cvr_skin_size_from_widget(w, h, lscale, &sw, &sh);
		chrome = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, sw, sh);
		ccr = cairo_create(chrome);
		paint_legacy_chrome(st, ccr, sw, sh);
		cairo_destroy(ccr);
		cairo_save(cr);
		cairo_scale(cr, lscale, lscale);
		cairo_set_source_surface(cr, chrome, 0, 0);
		cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
		cairo_paint(cr);
		cairo_restore(cr);
		cairo_surface_destroy(chrome);

		cairo_save(cr);
		cairo_scale(cr, lscale, lscale);
		cvr_draw_paint_interior(st, cr, sw, sh, phys);
		cairo_restore(cr);
	}
	cairo_destroy(cr);
	cairo_surface_flush(ref);
	cairo_surface_flush(actual);
	g_assert_cmpint(cairo_image_surface_get_width(ref), ==,
			cairo_image_surface_get_width(actual));
	g_assert_cmpint(cairo_image_surface_get_height(ref), ==,
			cairo_image_surface_get_height(actual));
	{
		gint stride = cairo_image_surface_get_stride(ref) / 4;
		const guint32 *pr = (const guint32 *)
			cairo_image_surface_get_data(ref);
		const guint32 *pa = (const guint32 *)
			cairo_image_surface_get_data(actual);

		for (gint i = 0; i < stride * h; i++)
			g_assert_cmphex(pa[i], ==, pr[i]);
	}
	cairo_surface_destroy(ref);
}

static guint tile_source_draws(void)
{
	guint count = 0;

	for (guint i = 0; i < cvr_stub_draw_count(); i++)
	{
		const CvrStubDraw *d = cvr_stub_draw(i);

		if (d->si == SKIN_PLEDIT && d->xdest == 0 && d->ydest == 0)
			count++;
	}
	return count;
}

static guint frame_or_control_draws(void)
{
	guint count = 0;

	for (guint i = 0; i < cvr_stub_draw_count(); i++)
	{
		const CvrStubDraw *d = cvr_stub_draw(i);

		if (d->si == SKIN_CBUTTONS || d->si == SKIN_SHUFREP)
			count++;
		else if (d->si == SKIN_PLEDIT &&
			 !(d->xsrc == 52 && d->ysrc == 53))
			count++;
	}
	return count;
}

#endif
