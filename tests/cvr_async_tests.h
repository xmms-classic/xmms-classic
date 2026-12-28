/*
 * CoverViewerXP plugin for XMMS Classic
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#ifndef CVR_ASYNC_TESTS_H
#define CVR_ASYNC_TESTS_H

#include <glib.h>
#include <glib/gstdio.h>
#include <gdk-pixbuf/gdk-pixbuf.h>

#include "General/coverviewerxp/cvr_cache.h"
#include "General/coverviewerxp/cvr_load.h"
#include "General/coverviewerxp/cvr_paths.h"
#include "General/coverviewerxp/cvr_ui.h"
#include "cvr_dirty_fixture.h"

typedef struct
{
	GMutex lock;
	GCond cond;
	guint64 block_gen;
	guint delay_ms;
	gboolean entered;
	gboolean release;
	GThread *worker_thread;
} LoadGate;

static void load_gate_hook(guint64 generation, gpointer data)
{
	LoadGate *gate = data;

	g_mutex_lock(&gate->lock);
	if (gate->block_gen == generation)
	{
		gint64 deadline = g_get_monotonic_time() +
				  (gint64) gate->delay_ms * 1000;

		gate->entered = TRUE;
		gate->worker_thread = g_thread_self();
		g_cond_broadcast(&gate->cond);
		while (!gate->release)
		{
			if (gate->delay_ms == 0)
				g_cond_wait(&gate->cond, &gate->lock);
			else if (!g_cond_wait_until(&gate->cond, &gate->lock,
						    deadline))
				break;
		}
		gate->entered = FALSE;
		gate->release = FALSE;
	}
	g_mutex_unlock(&gate->lock);
}

static void load_gate_init(LoadGate *gate)
{
	g_mutex_init(&gate->lock);
	g_cond_init(&gate->cond);
}

static void load_gate_arm(LoadGate *gate, guint64 generation)
{
	g_mutex_lock(&gate->lock);
	gate->block_gen = generation;
	gate->entered = FALSE;
	gate->release = FALSE;
	g_mutex_unlock(&gate->lock);
}

static void load_gate_wait(LoadGate *gate)
{
	g_mutex_lock(&gate->lock);
	while (!gate->entered)
		g_cond_wait(&gate->cond, &gate->lock);
	g_mutex_unlock(&gate->lock);
}

static void load_gate_release(LoadGate *gate)
{
	g_mutex_lock(&gate->lock);
	gate->release = TRUE;
	g_cond_broadcast(&gate->cond);
	g_mutex_unlock(&gate->lock);
}

static void load_gate_clear(LoadGate *gate)
{
	cvr_load_set_test_hook(NULL, NULL);
	g_mutex_clear(&gate->lock);
	g_cond_clear(&gate->cond);
}

static void load_wait_worker_idle(CvrState *st)
{
	CvrLoader *loader = st ? st->loader : NULL;

	if (!loader)
		return;
	g_mutex_lock(&loader->lock);
	while (loader->running || loader->pending_track || loader->pending_aux)
		g_cond_wait(&loader->cond, &loader->lock);
	g_mutex_unlock(&loader->lock);
}

static void save_cover_file(const gchar *path, guint32 rgba, gint width,
			    gint height)
{
	GdkPixbuf *pix = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8,
					width, height);

	g_assert_nonnull(pix);
	gdk_pixbuf_fill(pix, rgba);
	g_assert_true(gdk_pixbuf_save(pix, path, "png", NULL, NULL));
	g_object_unref(pix);
}

static gchar *make_cover(const gchar *dir, const gchar *name, guint32 rgba,
			 gint width, gint height)
{
	gchar *path = g_build_filename(dir, name, NULL);

	g_mkdir_with_parents(dir, 0700);
	save_cover_file(path, rgba, width, height);
	return path;
}

static guint32 pixbuf_pixel(GdkPixbuf *pix)
{
	const guchar *data;
	gint channels;

	if (!pix)
		return 0;
	data = gdk_pixbuf_get_pixels(pix);
	channels = gdk_pixbuf_get_n_channels(pix);
	return ((guint32) data[0] << 24) | ((guint32) data[1] << 16) |
	       ((guint32) data[2] << 8) |
	       (channels >= 4 ? data[3] : 0xff);
}

static gchar *write_lyrics(DirtyFixture *f, const gchar *artist,
			   const gchar *title, const gchar *text)
{
	gchar *lyrics_dir = g_build_filename(f->user, "Lyrics", NULL);
	gchar *path = cvr_lyrics_file_path(artist, title);

	g_mkdir_with_parents(lyrics_dir, 0700);
	if (!g_file_set_contents(path, text, -1, NULL))
		g_assert_not_reached();
	g_free(lyrics_dir);
	return path;
}

static gchar *write_track(const gchar *dir, const gchar *name)
{
	gchar *path = g_build_filename(dir, name, NULL);

	g_mkdir_with_parents(dir, 0700);
	if (!g_file_set_contents(path, "audio", 5, NULL))
		g_assert_not_reached();
	return path;
}

static CvrState *async_state_new(DirtyFixture *f, const gchar *dir,
				 const gchar *filename, const gchar *title)
{
	CvrState *st = cvr_state_new();
	gchar *track = write_track(dir, filename);

	st->cfg.slideshow = FALSE;
	st->cfg.show_buttons = FALSE;
	st->cfg.show_title = TRUE;
	st->cfg.show_index = TRUE;
	st->cfg.lyrics_enabled = TRUE;
	st->cfg.window_width = 300;
	st->cfg.window_height = 230;
	st->lyrics_visible = TRUE;
	g_free(st->cfg.cover_directory);
	st->cfg.cover_directory = g_strdup(dir);
	cvr_window_update_track(st, track, title);
	cvr_load_wait(st);
	g_free(track);
	return st;
}

#endif
