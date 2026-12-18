/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "config.h"

#include <gtk/gtk.h>
#include <glib/gstdio.h>
#include <errno.h>

#include "xmms/i18n.h"
#include "dialogs.h"

static GtkWidget *new_dialog(const gchar *title, const gchar *heading,
			     GtkWidget **box_out)
{
	GtkWidget *window = gtk_window_new();
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	GtkWidget *label = gtk_label_new(heading);

	gtk_window_set_title(GTK_WINDOW(window), title);
	gtk_window_set_resizable(GTK_WINDOW(window), FALSE);
	gtk_widget_add_css_class(label, "title-2");
	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_box_append(GTK_BOX(box), label);
	gtk_widget_set_margin_start(box, 18);
	gtk_widget_set_margin_end(box, 18);
	gtk_widget_set_margin_top(box, 18);
	gtk_widget_set_margin_bottom(box, 18);
	gtk_window_set_child(GTK_WINDOW(window), box);
	*box_out = box;
	return window;
}

static void add_close_button(GtkWidget *window, GtkWidget *box)
{
	GtkWidget *close = gtk_button_new_with_label(_("Close"));

	gtk_widget_set_halign(close, GTK_ALIGN_END);
	g_signal_connect_swapped(close, "clicked",
				 G_CALLBACK(gtk_window_destroy), window);
	gtk_box_append(GTK_BOX(box), close);
	gtk_window_set_default_widget(GTK_WINDOW(window), close);
}

static gchar *config_path(const gchar *name)
{
	return g_build_filename(g_get_user_config_dir(), "xmms-classic",
				name, NULL);
}

static gchar *pipe_path(void)
{
	return config_path("santa-dj-pipe");
}

static gchar *keep_awake_path(void)
{
	return config_path("santa-dj-keep-awake");
}

gboolean santa_dj_pipe_enabled(void)
{
	g_autofree gchar *path = pipe_path();

	return g_file_test(path, G_FILE_TEST_IS_REGULAR);
}

gboolean santa_dj_keep_awake_enabled(void)
{
	g_autofree gchar *path = keep_awake_path();
	g_autofree gchar *contents = NULL;

	if (!g_file_get_contents(path, &contents, NULL, NULL))
		return TRUE;
	g_strstrip(contents);
	return g_strcmp0(contents, "disabled") != 0;
}

static gboolean save_keep_awake(gboolean enabled)
{
	g_autofree gchar *path = keep_awake_path();
	g_autofree gchar *dir = g_path_get_dirname(path);

	return g_mkdir_with_parents(dir, 0700) == 0 &&
	       g_file_set_contents(path, enabled ? "enabled\n" : "disabled\n",
				   -1, NULL);
}

static void toggle_keep_awake(GtkCheckButton *button, gpointer data)
{
	gboolean enabled = gtk_check_button_get_active(button);

	(void) data;
	if (!save_keep_awake(enabled))
	{
		g_warning("Santa DJ: could not save the keep-awake setting");
		g_signal_handlers_block_by_func(button, toggle_keep_awake,
						NULL);
		gtk_check_button_set_active(button, !enabled);
		g_signal_handlers_unblock_by_func(button, toggle_keep_awake,
						  NULL);
	}
}

static void toggle_pipe(GtkCheckButton *button, gpointer data)
{
	g_autofree gchar *path = pipe_path();
	g_autofree gchar *dir = g_path_get_dirname(path);
	gboolean enabled = gtk_check_button_get_active(button);
	gboolean saved;

	(void) data;
	if (enabled)
		saved = g_mkdir_with_parents(dir, 0700) == 0 &&
			g_file_set_contents(path, "enabled\n", -1, NULL);
	else
		saved = g_unlink(path) == 0 || errno == ENOENT;
	if (!saved)
	{
		g_warning("Santa DJ: could not update %s", path);
		g_signal_handlers_block_by_func(button, toggle_pipe, NULL);
		gtk_check_button_set_active(button, !enabled);
		g_signal_handlers_unblock_by_func(button, toggle_pipe, NULL);
	}
}

static GtkWidget *add_section(GtkWidget *box, const gchar *title)
{
	GtkWidget *section = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	GtkWidget *heading = gtk_label_new(title);

	gtk_label_set_xalign(GTK_LABEL(heading), 0.0);
	gtk_widget_add_css_class(heading, "heading");
	gtk_box_append(GTK_BOX(section), heading);
	gtk_box_append(GTK_BOX(box), section);
	return section;
}

void santa_dj_show_configure(void)
{
	GtkWidget *box;
	GtkWidget *window = new_dialog(
		_("Santa DJ Visualization Configuration"),
		_("Santa DJ Visualization"), &box);
	GtkWidget *scene = add_section(box, _("Scene"));
	GtkWidget *fullscreen = add_section(box, _("Fullscreen"));
	GtkWidget *pipe = gtk_check_button_new_with_label(
		_("Santa tobacco pipe"));
	GtkWidget *keep_awake = gtk_check_button_new_with_label(
		_("Keep screen awake"));
	GtkWidget *drinks = gtk_check_button_new_with_label(
		_("Empty drinks accumulating over time"));

	gtk_check_button_set_active(GTK_CHECK_BUTTON(pipe), santa_dj_pipe_enabled());
	g_signal_connect(pipe, "toggled", G_CALLBACK(toggle_pipe), NULL);
	gtk_check_button_set_active(GTK_CHECK_BUTTON(keep_awake),
				    santa_dj_keep_awake_enabled());
	gtk_widget_set_tooltip_text(
		keep_awake,
		_("Prevents the screen saver while the visualization is "
		   "fullscreen."));
	g_signal_connect(keep_awake, "toggled",
			 G_CALLBACK(toggle_keep_awake), NULL);
	gtk_widget_set_sensitive(drinks, FALSE);
	gtk_box_append(GTK_BOX(scene), pipe);
	gtk_box_append(GTK_BOX(scene), drinks);
	gtk_box_append(GTK_BOX(fullscreen), keep_awake);
	add_close_button(window, box);
	gtk_window_present(GTK_WINDOW(window));
}

void santa_dj_show_about(void)
{
	GtkWidget *box;
	GtkWidget *window = new_dialog(_("About Santa DJ Visualization"),
				       _("Santa DJ Visualization"), &box);
	GtkWidget *details = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
	GtkWidget *author = gtk_label_new(_("Tuomo Tuunanen"));
	GtkWidget *created = gtk_label_new(_("Created in December 2026"));
	GtkWidget *shortcuts = gtk_label_new(_("Keyboard shortcuts"));
	GtkWidget *fullscreen = gtk_label_new(
		_("F11 or Alt+Enter: Toggle fullscreen"));
	GtkWidget *leave = gtk_label_new(_("Escape: Leave fullscreen"));

	gtk_label_set_xalign(GTK_LABEL(author), 0.0);
	gtk_label_set_xalign(GTK_LABEL(created), 0.0);
	gtk_label_set_xalign(GTK_LABEL(shortcuts), 0.0);
	gtk_label_set_xalign(GTK_LABEL(fullscreen), 0.0);
	gtk_label_set_xalign(GTK_LABEL(leave), 0.0);
	gtk_widget_add_css_class(created, "dim-label");
	gtk_widget_add_css_class(shortcuts, "heading");
	gtk_widget_set_margin_top(shortcuts, 8);
	gtk_box_append(GTK_BOX(details), author);
	gtk_box_append(GTK_BOX(details), created);
	gtk_box_append(GTK_BOX(details), shortcuts);
	gtk_box_append(GTK_BOX(details), fullscreen);
	gtk_box_append(GTK_BOX(details), leave);
	gtk_box_append(GTK_BOX(box), details);
	add_close_button(window, box);
	gtk_window_present(GTK_WINDOW(window));
}
