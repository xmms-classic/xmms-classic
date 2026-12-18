/*
 * CoverViewerXP plugin for XMMS Classic
 * Copyright (C) 2026 XMMS Classic contributors
 * Based on XMMS CoverViewerXP by Eric "Caligari" Villani (2003-2004)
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
#include "cvr_ui.h"

#include <string.h>

typedef struct
{
	CvrState *st;
	GtkWidget *window;
	GtkWidget *list;
	GtkWidget *status;
	GtkWidget *delete_button;
	GtkWidget *icon_button;
	gchar *selected_path;
} ManagerUi;

static void manager_status(ManagerUi *ui, const gchar *text)
{
	gtk_label_set_text(GTK_LABEL(ui->status), text ? text : "");
}

static void manager_rebuild(ManagerUi *ui)
{
	CvrState *st = ui->st;
	GtkWidget *child;
	guint i;

	while ((child = gtk_widget_get_first_child(ui->list)) != NULL)
		gtk_list_box_remove(GTK_LIST_BOX(ui->list), child);
	g_clear_pointer(&ui->selected_path, g_free);
	if (!st->covers || st->covers->paths->len == 0)
	{
		GtkWidget *row = gtk_list_box_row_new();
		GtkWidget *label = gtk_label_new("No covers found");
		gtk_widget_set_margin_start(label, 8);
		gtk_widget_set_margin_end(label, 8);
		gtk_widget_set_margin_top(label, 8);
		gtk_widget_set_margin_bottom(label, 8);
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
		gtk_list_box_append(GTK_LIST_BOX(ui->list), row);
		return;
	}
	for (i = 0; i < st->covers->paths->len; i++)
	{
		const gchar *path = g_ptr_array_index(st->covers->paths, i);
		GtkWidget *row = gtk_list_box_row_new();
		GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
		gchar *base = g_path_get_basename(path);
		GtkWidget *label = gtk_label_new(base);
		GdkPixbuf *pixbuf = cvr_pixbuf_from_file(path);
		GtkWidget *image = NULL;

		g_free(base);

		if (pixbuf)
		{
			GdkPixbuf *small = gdk_pixbuf_scale_simple(
				pixbuf, 48, 48, GDK_INTERP_BILINEAR);
			if (small)
			{
				GdkTexture *texture =
					gdk_texture_new_for_pixbuf(small);
				image = gtk_image_new_from_paintable(
					GDK_PAINTABLE(texture));
				gtk_image_set_pixel_size(GTK_IMAGE(image), 48);
				g_object_unref(texture);
				g_object_unref(small);
			}
			g_object_unref(pixbuf);
		}
		if (!image)
			image = gtk_image_new_from_icon_name("image-missing");
		gtk_widget_set_margin_start(box, 6);
		gtk_widget_set_margin_end(box, 6);
		gtk_widget_set_margin_top(box, 4);
		gtk_widget_set_margin_bottom(box, 4);
		gtk_box_append(GTK_BOX(box), image);
		gtk_label_set_xalign(GTK_LABEL(label), 0.0);
		gtk_widget_set_hexpand(label, TRUE);
		gtk_box_append(GTK_BOX(box), label);
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
		g_object_set_data_full(G_OBJECT(row), "cvr-path",
				       g_strdup(path), g_free);
		gtk_list_box_append(GTK_LIST_BOX(ui->list), row);
	}
}

static void refresh_state_covers(CvrState *st)
{
	cvr_cover_list_free(st->covers);
	st->covers = cvr_covers_find(st->info, st->current_file,
				     st->cfg.cover_directory,
				     st->cfg.cover_keywords);
	if (st->covers->paths->len == 0)
		st->cover_index = 0;
	else if (st->cover_index >= st->covers->paths->len)
		st->cover_index = 0;
	st->slide_elapsed_ms = 0;
	cvr_window_reload_cover(st);
}

static void selection_changed(GtkListBox *list, GtkListBoxRow *row,
			      gpointer data)
{
	ManagerUi *ui = data;
	const gchar *path = NULL;

	if (row)
		path = g_object_get_data(G_OBJECT(row), "cvr-path");
	g_free(ui->selected_path);
	ui->selected_path = path ? g_strdup(path) : NULL;
	gtk_widget_set_sensitive(ui->delete_button, path != NULL);
	gtk_widget_set_sensitive(ui->icon_button, path != NULL);
}

static void manager_destroyed(GtkWidget *widget, gpointer data)
{
	ManagerUi *ui = data;

	(void) widget;
	ui->st->manager_window = NULL;
	g_clear_pointer(&ui->selected_path, g_free);
}

static void manager_close_cb(GtkButton *button, gpointer data)
{
	ManagerUi *ui = data;

	(void) button;
	gtk_window_destroy(GTK_WINDOW(ui->window));
}

static void add_finish(GObject *source, GAsyncResult *result, gpointer data)
{
	ManagerUi *ui = data;
	GError *error = NULL;
	GFile *file = gtk_file_dialog_open_finish(GTK_FILE_DIALOG(source),
						  result, &error);

	if (file)
	{
		gchar *path = g_file_get_path(file);
		if (path)
		{
			GError *copy_error = NULL;
			gchar *dest = cvr_cover_add_from_file(
				&ui->st->cfg, ui->st->info, path, &copy_error);
			if (dest)
			{
				manager_status(ui, "Cover added");
				g_free(dest);
				refresh_state_covers(ui->st);
				manager_rebuild(ui);
			}
			else
			{
				manager_status(ui, copy_error ?
					       copy_error->message : "Could not add cover");
				g_clear_error(&copy_error);
			}
			g_free(path);
		}
		g_object_unref(file);
	}
	if (error)
	{
		manager_status(ui, error->message);
		g_error_free(error);
	}
}

static void add_cb(GtkButton *button, gpointer data)
{
	ManagerUi *ui = data;
	GtkFileDialog *dialog = gtk_file_dialog_new();
	GListStore *filters = g_list_store_new(GTK_TYPE_FILE_FILTER);
	GtkFileFilter *filter = gtk_file_filter_new();

	(void) button;
	gtk_file_filter_set_name(filter, "Images");
	gtk_file_filter_add_pixbuf_formats(filter);
	g_list_store_append(filters, filter);
	gtk_file_dialog_set_filters(dialog, G_LIST_MODEL(filters));
	gtk_file_dialog_set_title(dialog, "Add cover image");
	gtk_file_dialog_open(dialog, GTK_WINDOW(ui->window), NULL,
			     add_finish, ui);
	g_object_unref(filter);
	g_object_unref(filters);
	g_object_unref(dialog);
}

static void delete_cb(GtkButton *button, gpointer data)
{
	ManagerUi *ui = data;
	GError *error = NULL;

	(void) button;
	if (!ui->selected_path)
		return;
	if (cvr_cover_remove(ui->selected_path, &error))
	{
		manager_status(ui, "Cover deleted");
		refresh_state_covers(ui->st);
		manager_rebuild(ui);
	}
	else
	{
		manager_status(ui, error ? error->message : "Could not delete cover");
		g_clear_error(&error);
	}
}

static void icon_cb(GtkButton *button, gpointer data)
{
	ManagerUi *ui = data;
	GError *error = NULL;
	const gchar *album_dir = ui->st->covers ? ui->st->covers->album_dir : NULL;
	const gchar *image = ui->selected_path;
	gchar *fallback = NULL;

	(void) button;
	if (!image && ui->st->covers && ui->st->covers->paths->len > 0)
	{
		fallback = g_strdup(g_ptr_array_index(ui->st->covers->paths,
						     ui->st->cover_index));
		image = fallback;
	}
	if (cvr_save_folder_icon(image, album_dir, &error))
		manager_status(ui, "Folder icon saved as cover.png");
	else
	{
		manager_status(ui, error ? error->message :
			       "Could not create folder icon");
		g_clear_error(&error);
	}
	g_free(fallback);
}

void cvr_manager_show(CvrState *st)
{
	ManagerUi *ui;
	GtkWidget *vbox;
	GtkWidget *scrolled;
	GtkWidget *bbox;
	GtkWidget *add;
	GtkWidget *close;

	if (!st)
		return;
	if (st->manager_window)
	{
		gtk_window_present(GTK_WINDOW(st->manager_window));
		return;
	}
	ui = g_new0(ManagerUi, 1);
	ui->st = st;
	ui->window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(ui->window),
			     "CoverViewerXP Cover Manager");
	gtk_window_set_default_size(GTK_WINDOW(ui->window), 420, 360);
	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	ui->list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(ui->list),
					GTK_SELECTION_SINGLE);
	g_signal_connect(ui->list, "row-selected",
			 G_CALLBACK(selection_changed), ui);
	scrolled = gtk_scrolled_window_new();
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), ui->list);
	gtk_widget_set_vexpand(scrolled, TRUE);
	gtk_box_append(GTK_BOX(vbox), scrolled);
	ui->status = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(ui->status), 0.0);
	gtk_box_append(GTK_BOX(vbox), ui->status);
	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	add = gtk_button_new_with_label("Add cover...");
	ui->delete_button = gtk_button_new_with_label("Delete");
	ui->icon_button = gtk_button_new_with_label("Set folder icon");
	close = gtk_button_new_with_label("Close");
	gtk_widget_set_sensitive(ui->delete_button, FALSE);
	gtk_widget_set_sensitive(ui->icon_button, FALSE);
	g_signal_connect(add, "clicked", G_CALLBACK(add_cb), ui);
	g_signal_connect(ui->delete_button, "clicked",
			 G_CALLBACK(delete_cb), ui);
	g_signal_connect(ui->icon_button, "clicked", G_CALLBACK(icon_cb), ui);
	g_signal_connect(close, "clicked", G_CALLBACK(manager_close_cb), ui);
	gtk_box_append(GTK_BOX(bbox), add);
	gtk_box_append(GTK_BOX(bbox), ui->delete_button);
	gtk_box_append(GTK_BOX(bbox), ui->icon_button);
	gtk_widget_set_hexpand(bbox, TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(vbox), bbox);
	gtk_window_set_child(GTK_WINDOW(ui->window), vbox);
	st->manager_window = ui->window;
	g_object_set_data_full(G_OBJECT(ui->window), "cvr-manager-ui", ui,
			       g_free);
	g_signal_connect(ui->window, "destroy", G_CALLBACK(manager_destroyed),
			 ui);
	manager_rebuild(ui);
	gtk_window_present(GTK_WINDOW(ui->window));
}
