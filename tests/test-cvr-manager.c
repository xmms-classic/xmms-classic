/* CoverViewerXP manager thumbnail test.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <gtk/gtk.h>
#include <glib/gstdio.h>
#include <gdk-pixbuf/gdk-pixbuf.h>

#include "General/coverviewerxp/cvr_ui.h"
#include "General/coverviewerxp/cvr_cache.h"

gchar *cvr_cover_add_from_file(const CvrConfig *cfg, const CvrTrackInfo *info,
			       const gchar *source_path, GError **error)
{
	(void) cfg; (void) info; (void) source_path; (void) error;
	return NULL;
}

gboolean cvr_cover_remove(const gchar *path, GError **error)
{
	(void) path; (void) error;
	return FALSE;
}

gboolean cvr_save_folder_icon(const gchar *image_path,
			      const gchar *album_dir, GError **error)
{
	(void) image_path; (void) album_dir; (void) error;
	return FALSE;
}

void cvr_window_refresh_covers(CvrState *st)
{
	(void) st;
}

GdkPixbuf *cvr_pixbuf_from_file_bounded(const gchar *path, gint max_edge,
					GCancellable *cancel)
{
	(void) max_edge;
	(void) cancel;
	return gdk_pixbuf_new_from_file(path, NULL);
}

static void save_image(const gchar *path, guint32 rgba)
{
	GdkPixbuf *pix = gdk_pixbuf_new(GDK_COLORSPACE_RGB, TRUE, 8, 64, 64);
	GError *error = NULL;

	g_assert_nonnull(pix);
	gdk_pixbuf_fill(pix, rgba);
	g_assert_true(gdk_pixbuf_save(pix, path, "png", &error, NULL));
	g_assert_no_error(error);
	g_object_unref(pix);
}

static GtkWidget *find_widget(GtkWidget *root, GType type)
{
	GtkWidget *child, *found;

	if (G_TYPE_CHECK_INSTANCE_TYPE(root, type))
		return root;
	for (child = gtk_widget_get_first_child(root); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		found = find_widget(child, type);
		if (found)
			return found;
	}
	return NULL;
}

static void test_manager_thumbnails_shared(void)
{
	g_autofree gchar *dir = g_dir_make_tmp("cvr-manager-XXXXXX", NULL);
	g_autofree gchar *first = g_build_filename(dir, "first.png", NULL);
	g_autofree gchar *second = g_build_filename(dir, "second.png", NULL);
	GtkWidget *list, *row, *image;
	GdkPaintable *paintable;
	GdkPixbuf *small;
	guint cache_count;
	CvrCoverList covers = { 0 };
	CvrState st = { 0 };

	g_assert_nonnull(dir);
	save_image(first, 0xff3366ffu);
	save_image(second, 0xff66ff33u);
	covers.paths = g_ptr_array_new_with_free_func(g_free);
	g_ptr_array_add(covers.paths, g_strdup(first));
	g_ptr_array_add(covers.paths, g_strdup(second));
	st.covers = &covers;

	cvr_manager_show(&st);
	g_assert_nonnull(st.manager_window);
	list = find_widget(st.manager_window, GTK_TYPE_LIST_BOX);
	g_assert_nonnull(list);
	g_assert_cmpint(gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), 0) != NULL, ==, 1);
	g_assert_cmpint(gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), 1) != NULL, ==, 1);
	g_assert_null(gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), 2));
	row = GTK_WIDGET(gtk_list_box_get_row_at_index(GTK_LIST_BOX(list), 0));
	image = find_widget(row, GTK_TYPE_IMAGE);
	g_assert_nonnull(image);
	paintable = gtk_image_get_paintable(GTK_IMAGE(image));
	g_assert_true(GDK_IS_TEXTURE(paintable));
	g_assert_cmpint(gdk_texture_get_width(GDK_TEXTURE(paintable)), ==,
			CVR_MANAGER_THUMB);
	cache_count = g_hash_table_size(st.thumb_cache);
	g_assert_cmpuint(cache_count, ==, 2);
	cache_count = g_hash_table_size(st.thumb_source_cache);
	g_assert_cmpuint(cache_count, ==, 2);

	small = cvr_cache_thumb(&st, first, 30, 28);
	g_assert_nonnull(small);
	cache_count = g_hash_table_size(st.thumb_source_cache);
	g_assert_cmpuint(cache_count, ==, 2);
	cache_count = g_hash_table_size(st.thumb_cache);
	g_assert_cmpuint(cache_count, ==, 3);
	gtk_window_destroy(GTK_WINDOW(st.manager_window));
	cvr_thumb_cache_invalidate(&st);
	g_clear_object(&st.manager_window);
	g_ptr_array_free(covers.paths, TRUE);
	g_remove(first);
	g_remove(second);
	g_rmdir(dir);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_log_set_always_fatal(G_LOG_LEVEL_ERROR);
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	gtk_init();
	g_test_add_func("/coverviewerxp/manager-thumbnails-shared",
			test_manager_thumbnails_shared);
	return g_test_run();
}
