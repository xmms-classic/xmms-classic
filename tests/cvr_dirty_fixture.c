/* Shared dirty-area fixture for CoverViewerXP tests.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "cvr_dirty_fixture.h"

#include <glib/gstdio.h>
#include <gdk-pixbuf/gdk-pixbuf.h>

#include "General/coverviewerxp/cvr_cache.h"
#include "General/coverviewerxp/cvr_resize.h"
#include "xmms/widget.h"
#include "xmms/skinnedwin.h"
#include "xmms/vis.h"
#include "xmms/main.h"
#include "cvr_draw_work.h"
#include "General/coverviewerxp/cvr_notify.h"
#include "cvr_notify_stub.h"
#include "cvr_stub_skin.h"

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

CvrState *dirty_state_new(DirtyFixture *f)
{
	CvrState *st = cvr_state_new();

	st->cfg.slideshow = FALSE;
	st->cfg.show_buttons = FALSE;
	st->cfg.show_title = TRUE;
	st->cfg.show_index = TRUE;
	st->cfg.lyrics_enabled = TRUE;
	cfg.doublesize = 0;
	st->lyrics_visible = TRUE;
	st->cfg.window_width = 300;
	st->cfg.window_height = 230;
	g_free(st->cfg.cover_directory);
	st->cfg.cover_directory = g_strdup(f->album);
	cvr_window_update_track(st, f->track, "Dirty Song");
	cvr_load_wait(st);
	g_free(st->current_file);
	st->current_file = g_strdup(f->track);
	g_assert_nonnull(st->covers);
	g_assert_cmpuint(st->covers->paths->len, ==, 3);
	st->area = (GtkWidget *) st;
	cvr_stub_set_title("A Very Long Track Title That Must Scroll Past The Band");
	cvr_test_notify_reset();
	cvr_test_playlist_set_current(f->track, "Dirty Song");
	cvr_notify_connect(st);
	return st;
}

void dirty_state_free(CvrState *st)
{
	cvr_notify_disconnect(st);
	cvr_test_notify_reset();
	cvr_resize_cancel(st);
	cfg.doublesize = 0;
	cfg.shuffle = FALSE;
	cfg.repeat = FALSE;
	cvr_draw_work_set_widget_size(0, 0);
	st->window = NULL;
	st->area = NULL;
	cvr_state_free(st);
}
