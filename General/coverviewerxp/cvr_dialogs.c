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
	GtkWidget *cover_dir;
	GtkWidget *keywords;
	GtkWidget *empty_picture;
	GtkWidget *title_format;
	GtkWidget *font;
	GtkWidget *interval;
	GtkWidget *preserve_ratio;
	GtkWidget *slideshow;
	GtkWidget *skinned;
	GtkWidget *show_buttons;
	GtkWidget *show_index;
	GtkWidget *show_title;
	GtkWidget *auto_hide;
	GtkWidget *fullscreen;
	GtkWidget *lyrics_enabled;
} SettingsUi;

static void set_entry(GtkWidget *entry, const gchar *text)
{
	gtk_editable_set_text(GTK_EDITABLE(entry), text ? text : "");
}

static gchar *entry_text(GtkWidget *entry)
{
	return g_strdup(gtk_editable_get_text(GTK_EDITABLE(entry)));
}

static GtkWidget *add_row(GtkWidget *grid, gint row, const gchar *label,
			  GtkWidget *widget)
{
	GtkWidget *lbl = gtk_label_new(label);

	gtk_label_set_xalign(GTK_LABEL(lbl), 0.0);
	gtk_grid_attach(GTK_GRID(grid), lbl, 0, row, 1, 1);
	gtk_widget_set_hexpand(widget, TRUE);
	gtk_grid_attach(GTK_GRID(grid), widget, 1, row, 1, 1);
	return widget;
}

static GtkWidget *add_check(GtkWidget *box, const gchar *label, gboolean active)
{
	GtkWidget *check = gtk_check_button_new_with_label(label);

	gtk_check_button_set_active(GTK_CHECK_BUTTON(check), active);
	gtk_box_append(GTK_BOX(box), check);
	return check;
}

static void folder_selected(GObject *source, GAsyncResult *result,
			    gpointer data)
{
	GtkWidget *entry = data;
	GFile *file;
	GError *error = NULL;

	file = gtk_file_dialog_select_folder_finish(GTK_FILE_DIALOG(source),
						    result, &error);
	if (file)
	{
		gchar *path = g_file_get_path(file);
		if (path)
			set_entry(entry, path);
		g_free(path);
		g_object_unref(file);
	}
	if (error)
		g_error_free(error);
}

static void browse_cb(GtkButton *button, gpointer data)
{
	GtkWidget *entry = data;
	GtkFileDialog *dialog = gtk_file_dialog_new();
	GtkRoot *root = gtk_widget_get_root(GTK_WIDGET(button));

	gtk_file_dialog_set_title(dialog, "Select directory");
	gtk_file_dialog_select_folder(dialog,
				      root ? GTK_WINDOW(root) : NULL,
				      NULL, folder_selected, entry);
	g_object_unref(dialog);
}

static gchar *replace_owned(gchar *old, gchar *value)
{
	g_free(old);
	return value;
}

static void apply_cb(GtkButton *button, gpointer data)
{
	SettingsUi *ui = data;
	CvrState *st = ui->st;

	(void) button;
	st->cfg.cover_directory = replace_owned(st->cfg.cover_directory,
						entry_text(ui->cover_dir));
	st->cfg.cover_keywords = replace_owned(st->cfg.cover_keywords,
					       entry_text(ui->keywords));
	st->cfg.empty_picture = replace_owned(st->cfg.empty_picture,
					      entry_text(ui->empty_picture));
	st->cfg.title_format = replace_owned(st->cfg.title_format,
					     entry_text(ui->title_format));
	st->cfg.font = replace_owned(st->cfg.font, entry_text(ui->font));
	st->cfg.slideshow_interval_ms =
		(gint) (gtk_spin_button_get_value(GTK_SPIN_BUTTON(ui->interval)) *
			1000.0);
	st->cfg.preserve_ratio = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(ui->preserve_ratio));
	st->cfg.slideshow = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(ui->slideshow));
	st->cfg.skinned = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(ui->skinned));
	st->cfg.show_buttons = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(ui->show_buttons));
	st->cfg.show_index = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(ui->show_index));
	st->cfg.show_title = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(ui->show_title));
	st->cfg.auto_hide = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(ui->auto_hide));
	st->cfg.fullscreen = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(ui->fullscreen));
	st->cfg.lyrics_enabled = gtk_check_button_get_active(
		GTK_CHECK_BUTTON(ui->lyrics_enabled));
	cvr_window_apply_config(st);
}

static void close_cb(GtkButton *button, gpointer data)
{
	GtkWidget *window = data;

	(void) button;
	gtk_window_destroy(GTK_WINDOW(window));
}

static void settings_destroyed(GtkWidget *widget, gpointer data)
{
	CvrState *st = data;

	(void) widget;
	st->settings_window = NULL;
	if (!st->window)
		cvr_state_free(st);
}

void cvr_dialogs_settings(CvrState *st)
{
	GtkWidget *window;
	GtkWidget *vbox;
	GtkWidget *grid;
	GtkWidget *scrolled;
	GtkWidget *checks;
	GtkWidget *bbox;
	GtkWidget *browse;
	GtkWidget *apply;
	GtkWidget *close;
	SettingsUi *ui;

	if (!st)
		return;
	if (st->settings_window)
	{
		gtk_window_present(GTK_WINDOW(st->settings_window));
		return;
	}
	ui = g_new0(SettingsUi, 1);
	ui->st = st;
	window = gtk_window_new();
	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_margin_start(vbox, 12);
	gtk_widget_set_margin_end(vbox, 12);
	gtk_widget_set_margin_top(vbox, 12);
	gtk_widget_set_margin_bottom(vbox, 12);
	grid = gtk_grid_new();
	gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
	gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
	checks = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	ui->cover_dir = gtk_entry_new();
	ui->keywords = gtk_entry_new();
	ui->empty_picture = gtk_entry_new();
	ui->title_format = gtk_entry_new();
	ui->font = gtk_entry_new();
	ui->interval = gtk_spin_button_new_with_range(1, 60, 1);
	gtk_spin_button_set_value(GTK_SPIN_BUTTON(ui->interval),
				  MAX(1, st->cfg.slideshow_interval_ms / 1000));
	set_entry(ui->cover_dir, st->cfg.cover_directory);
	set_entry(ui->keywords, st->cfg.cover_keywords);
	set_entry(ui->empty_picture, st->cfg.empty_picture);
	set_entry(ui->title_format, st->cfg.title_format);
	set_entry(ui->font, st->cfg.font);

	ui->preserve_ratio = add_check(checks, "Preserve image ratio",
				       st->cfg.preserve_ratio);
	ui->slideshow = add_check(checks, "Slideshow", st->cfg.slideshow);
	ui->skinned = add_check(checks, "Use current XMMS skin",
				st->cfg.skinned);
	ui->show_buttons = add_check(checks, "Show transport buttons",
				     st->cfg.show_buttons);
	ui->show_index = add_check(checks, "Show picture index",
				   st->cfg.show_index);
	ui->show_title = add_check(checks, "Show title", st->cfg.show_title);
	ui->auto_hide = add_check(checks, "Hide when no cover is available",
				  st->cfg.auto_hide);
	ui->fullscreen = add_check(checks, "Fullscreen", st->cfg.fullscreen);
	ui->lyrics_enabled = add_check(checks, "Enable lyrics",
				       st->cfg.lyrics_enabled);

	add_row(grid, 0, "Cover directory", ui->cover_dir);
	browse = gtk_button_new_with_label("Browse...");
	g_signal_connect(browse, "clicked", G_CALLBACK(browse_cb),
			 ui->cover_dir);
	gtk_grid_attach(GTK_GRID(grid), browse, 2, 0, 1, 1);
	add_row(grid, 1, "Image keywords", ui->keywords);
	add_row(grid, 2, "Default image", ui->empty_picture);
	add_row(grid, 3, "Title format", ui->title_format);
	add_row(grid, 4, "Font", ui->font);
	add_row(grid, 5, "Slideshow interval (seconds)", ui->interval);
	gtk_box_append(GTK_BOX(vbox), grid);
	scrolled = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled),
				       GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrolled), checks);
	gtk_widget_set_vexpand(scrolled, TRUE);
	gtk_box_append(GTK_BOX(vbox), scrolled);
	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	apply = gtk_button_new_with_label("Apply");
	close = gtk_button_new_with_label("Close");
	g_signal_connect(apply, "clicked", G_CALLBACK(apply_cb), ui);
	g_signal_connect(close, "clicked", G_CALLBACK(close_cb), window);
	gtk_box_append(GTK_BOX(bbox), apply);
	gtk_box_append(GTK_BOX(bbox), close);
	gtk_box_append(GTK_BOX(vbox), bbox);
	gtk_window_set_title(GTK_WINDOW(window), "CoverViewerXP Settings");
	gtk_window_set_default_size(GTK_WINDOW(window), 430, 360);
	gtk_window_set_child(GTK_WINDOW(window), vbox);
	st->settings_window = window;
	g_object_set_data_full(G_OBJECT(window), "cvr-settings-ui", ui,
			       g_free);
	g_signal_connect(window, "destroy", G_CALLBACK(settings_destroyed), st);
	gtk_window_present(GTK_WINDOW(window));
}

static void about_close_cb(GtkButton *button, gpointer data)
{
	(void) button;
	gtk_window_destroy(GTK_WINDOW(data));
}

static void about_destroyed(GtkWidget *widget, gpointer data)
{
	CvrState *st = data;

	(void) widget;
	st->about_window = NULL;
	if (!st->window)
		cvr_state_free(st);
}

void cvr_dialogs_about(CvrState *st)
{
	GtkWidget *window;
	GtkWidget *box;
	GtkWidget *label;
	GtkWidget *button;
	const gchar *text =
		"XMMS CoverViewerXP\n"
		"\"Images And Words\"\n\n"
		"Upstream author: Eric \"Caligari\" Villani\n"
		"Additional contributors: camico, aweil@corest.com\n"
		"Original development: 2003-2004\n"
		"License: GPL-2.0-or-later";

	if (!st)
		return;
	if (st->about_window)
	{
		gtk_window_present(GTK_WINDOW(st->about_window));
		return;
	}
	window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(window), "About CoverViewerXP");
	gtk_window_set_default_size(GTK_WINDOW(window), 420, 220);
	box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_set_margin_start(box, 16);
	gtk_widget_set_margin_end(box, 16);
	gtk_widget_set_margin_top(box, 16);
	gtk_widget_set_margin_bottom(box, 16);
	label = gtk_label_new(text);
	gtk_label_set_justify(GTK_LABEL(label), GTK_JUSTIFY_LEFT);
	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_box_append(GTK_BOX(box), label);
	button = gtk_button_new_with_label("Close");
	gtk_widget_set_halign(button, GTK_ALIGN_END);
	g_signal_connect(button, "clicked", G_CALLBACK(about_close_cb), window);
	gtk_box_append(GTK_BOX(box), button);
	gtk_window_set_child(GTK_WINDOW(window), box);
	st->about_window = window;
	g_signal_connect(window, "destroy", G_CALLBACK(about_destroyed), st);
	gtk_window_present(GTK_WINDOW(window));
}
