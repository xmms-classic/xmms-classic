/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 1998-2004  Peter Alm, Mikael Alm, Olle Hallnas,
 *                           Thomas Nilsson and 4Front Technologies
 *  Copyright (C) 2000-2004  Haavard Kvaalen
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#include "prefs_about.h"

#include <gdk/gdkkeysyms.h>

#include "config.h"
#include "i18n.h"
#include "xmms_logo.xpm"

#define CONTRIBUTORS_URL \
	"https://github.com/xmms-classic/xmms-classic/blob/main/CONTRIBUTORS.md"


static gboolean prefs_about_key_pressed(GtkEventControllerKey *controller,
					guint keyval, guint keycode,
					GdkModifierType state, gpointer data)
{
	GtkWindow *window = data;

	(void) controller;
	(void) keycode;
	(void) state;
	if (keyval != GDK_KEY_Escape)
		return FALSE;
	gtk_window_destroy(window);
	return TRUE;
}

GtkWidget *prefs_about_window_new(void)
{
	GtkWidget *about_window;
	GdkTexture *xmms_logo_texture;
	GtkWidget *about_vbox;
	GtkWidget *about_logo;
	GtkWidget *bbox, *close_btn;
	GtkWidget *label;
	GtkEventController *keys;
	gchar *text;

	about_window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(about_window), _("About XMMS Classic"));
	gtk_window_set_icon_name(GTK_WINDOW(about_window), PACKAGE);
	gtk_window_set_default_size(GTK_WINDOW(about_window), 440, -1);
	gtk_widget_set_size_request(about_window, 440, -1);

	keys = gtk_event_controller_key_new();
	g_signal_connect(keys, "key-pressed",
			 G_CALLBACK(prefs_about_key_pressed), about_window);
	gtk_widget_add_controller(about_window, keys);

	about_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_margin_start(about_vbox, 18);
	gtk_widget_set_margin_end(about_vbox, 18);
	gtk_widget_set_margin_top(about_vbox, 18);
	gtk_widget_set_margin_bottom(about_vbox, 18);
	gtk_window_set_child(GTK_WINDOW(about_window), about_vbox);

	xmms_logo_texture = gdk_texture_new_for_pixbuf(
		gdk_pixbuf_new_from_xpm_data((const char **) xmms_logo));
	about_logo = gtk_image_new_from_paintable(
		GDK_PAINTABLE(xmms_logo_texture));
	g_object_unref(xmms_logo_texture);
	gtk_image_set_pixel_size(GTK_IMAGE(about_logo), 96);
	gtk_widget_set_halign(about_logo, GTK_ALIGN_CENTER);
	gtk_box_append(GTK_BOX(about_vbox), about_logo);

	text = g_strdup_printf(_("XMMS Classic %s"), VERSION);
	label = gtk_label_new(text);
	g_free(text);
	gtk_widget_add_css_class(label, "title-1");
	gtk_box_append(GTK_BOX(about_vbox), label);

	label = gtk_label_new(_("Linux multimedia player"));
	gtk_box_append(GTK_BOX(about_vbox), label);

	text = g_strdup_printf(
		_("See the <a href=\"%s\">contributors</a> on GitHub."),
		CONTRIBUTORS_URL);
	label = gtk_label_new(NULL);
	gtk_label_set_markup(GTK_LABEL(label), text);
	g_free(text);
	gtk_widget_set_halign(label, GTK_ALIGN_CENTER);
	gtk_widget_set_margin_top(label, 8);
	gtk_box_append(GTK_BOX(about_vbox), label);

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_widget_set_margin_top(bbox, 4);
	gtk_box_append(GTK_BOX(about_vbox), bbox);

	close_btn = gtk_button_new_with_label(_("Close"));
	g_signal_connect_swapped(close_btn, "clicked",
				 G_CALLBACK(gtk_window_destroy), about_window);
	gtk_box_append(GTK_BOX(bbox), close_btn);
	gtk_window_set_default_widget(GTK_WINDOW(about_window), close_btn);

	return about_window;
}
