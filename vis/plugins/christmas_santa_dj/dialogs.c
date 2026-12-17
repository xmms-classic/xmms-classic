/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "config.h"

#include <gtk/gtk.h>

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

void santa_dj_show_configure(void)
{
	GtkWidget *box;
	GtkWidget *window = new_dialog(
		_("Santa DJ Visualization Configuration"),
		_("Santa DJ Visualization"), &box);
	GtkWidget *pipe = gtk_check_button_new_with_label(
		_("Santa tobacco pipe"));
	GtkWidget *drinks = gtk_check_button_new_with_label(
		_("Empty drinks accumulating over time"));

	gtk_widget_set_sensitive(pipe, FALSE);
	gtk_widget_set_sensitive(drinks, FALSE);
	gtk_box_append(GTK_BOX(box), pipe);
	gtk_box_append(GTK_BOX(box), drinks);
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

	gtk_label_set_xalign(GTK_LABEL(author), 0.0);
	gtk_label_set_xalign(GTK_LABEL(created), 0.0);
	gtk_widget_add_css_class(created, "dim-label");
	gtk_box_append(GTK_BOX(details), author);
	gtk_box_append(GTK_BOX(details), created);
	gtk_box_append(GTK_BOX(box), details);
	add_close_button(window, box);
	gtk_window_present(GTK_WINDOW(window));
}
