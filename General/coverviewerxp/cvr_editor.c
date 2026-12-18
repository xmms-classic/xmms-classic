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
#include "cvr_paths.h"

#include <string.h>

typedef struct
{
	CvrState *st;
	GtkWidget *window;
	GtkWidget *view;
	GtkWidget *status;
} EditorUi;

static gchar *buffer_text(GtkTextBuffer *buffer)
{
	GtkTextIter start, end;

	gtk_text_buffer_get_bounds(buffer, &start, &end);
	return gtk_text_buffer_get_text(buffer, &start, &end, FALSE);
}

static void update_status(EditorUi *ui)
{
	gchar *text = buffer_text(gtk_text_view_get_buffer(
				  GTK_TEXT_VIEW(ui->view)));
	CvrLrc *lrc = cvr_lrc_parse(text);
	gchar *status;

	if (!lrc->lines || lrc->lines->len == 0)
		status = g_strdup("Empty lyrics file");
	else if (lrc->timed)
		status = g_strdup_printf("Timed .lrc: %u lines",
					 lrc->lines->len);
	else
		status = g_strdup_printf("Untimed lyrics: %u lines",
					 lrc->lines->len);
	gtk_label_set_text(GTK_LABEL(ui->status), status);
	g_free(status);
	cvr_lrc_free(lrc);
	g_free(text);
}

static void buffer_changed(GtkTextBuffer *buffer, gpointer data)
{
	(void) buffer;
	update_status(data);
}

static void save_cb(GtkButton *button, gpointer data)
{
	EditorUi *ui = data;
	CvrState *st = ui->st;
	gchar *text, *path, *dir;
	GError *error = NULL;

	(void) button;
	if (!st->info)
	{
		gtk_label_set_text(GTK_LABEL(ui->status),
				   "No track is currently playing");
		return;
	}
	text = buffer_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(ui->view)));
	dir = cvr_lyrics_directory();
	if (!cvr_ensure_dir(dir))
	{
		gtk_label_set_text(GTK_LABEL(ui->status),
				   "Could not create lyrics directory");
		g_free(dir);
		g_free(text);
		return;
	}
	g_free(dir);
	path = cvr_lyrics_file_path(st->info->artist, st->info->title);
	if (!g_file_set_contents(path, text, -1, &error))
	{
		gchar *msg = g_strdup_printf("Save failed: %s",
					     error ? error->message : "unknown");
		gtk_label_set_text(GTK_LABEL(ui->status), msg);
		g_free(msg);
		g_clear_error(&error);
	}
	else
	{
		gtk_label_set_text(GTK_LABEL(ui->status), "Saved");
		cvr_window_reload_lyrics(st);
	}
	g_free(path);
	g_free(text);
}

static void close_cb(GtkButton *button, gpointer data)
{
	(void) button;
	gtk_window_destroy(GTK_WINDOW(data));
}

static void editor_destroyed(GtkWidget *widget, gpointer data)
{
	EditorUi *ui = data;

	(void) widget;
	ui->st->editor_window = NULL;
	ui->st->editor_buffer = NULL;
}

void cvr_editor_show(CvrState *st)
{
	EditorUi *ui;
	GtkWidget *vbox;
	GtkWidget *scrolled;
	GtkWidget *bbox;
	GtkWidget *save;
	GtkWidget *close;
	GtkTextBuffer *buffer;
	gchar *contents = NULL;

	if (!st)
		return;
	if (st->editor_window)
	{
		gtk_window_present(GTK_WINDOW(st->editor_window));
		return;
	}
	ui = g_new0(EditorUi, 1);
	ui->st = st;
	ui->window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(ui->window), "CoverViewerXP Lyrics Editor");
	gtk_window_set_default_size(GTK_WINDOW(ui->window), 520, 420);
	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_margin_start(vbox, 10);
	gtk_widget_set_margin_end(vbox, 10);
	gtk_widget_set_margin_top(vbox, 10);
	gtk_widget_set_margin_bottom(vbox, 10);
	ui->view = gtk_text_view_new();
	gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(ui->view), GTK_WRAP_WORD_CHAR);
	gtk_text_view_set_monospace(GTK_TEXT_VIEW(ui->view), TRUE);
	scrolled = gtk_scrolled_window_new();
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), ui->view);
	gtk_widget_set_vexpand(scrolled, TRUE);
	gtk_box_append(GTK_BOX(vbox), scrolled);
	ui->status = gtk_label_new("");
	gtk_label_set_xalign(GTK_LABEL(ui->status), 0.0);
	gtk_box_append(GTK_BOX(vbox), ui->status);
	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	save = gtk_button_new_with_label("Save");
	close = gtk_button_new_with_label("Close");
	g_signal_connect(save, "clicked", G_CALLBACK(save_cb), ui);
	g_signal_connect(close, "clicked", G_CALLBACK(close_cb), ui->window);
	gtk_box_append(GTK_BOX(bbox), save);
	gtk_box_append(GTK_BOX(bbox), close);
	gtk_box_append(GTK_BOX(vbox), bbox);
	gtk_window_set_child(GTK_WINDOW(ui->window), vbox);
	buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(ui->view));
	if (st->info)
	{
		gchar *path = cvr_lyrics_file_path(st->info->artist,
						   st->info->title);
		if (g_file_test(path, G_FILE_TEST_IS_REGULAR) &&
		    g_file_get_contents(path, &contents, NULL, NULL))
			gtk_text_buffer_set_text(buffer, contents, -1);
		g_free(contents);
		g_free(path);
	}
	g_signal_connect(buffer, "changed", G_CALLBACK(buffer_changed), ui);
	st->editor_window = ui->window;
	st->editor_buffer = buffer;
	g_object_set_data_full(G_OBJECT(ui->window), "cvr-editor-ui", ui,
			       g_free);
	g_signal_connect(ui->window, "destroy", G_CALLBACK(editor_destroyed),
			 ui);
	update_status(ui);
	gtk_window_present(GTK_WINDOW(ui->window));
}
