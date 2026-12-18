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


static const char *credit_text[] =
{N_("Main Programming:") ,
	N_("Peter Alm"),
	NULL,
 N_("Additional Programming:"),
	N_("Haavard Kvaalen"),
	N_("Derrik Pates"),
	NULL,
 N_("With Additional Help:"),
	N_("Tony Arcieri"),
	N_("Sean Atkinson"),
	N_("Jorn Baayen"),
	N_("James M. Cape"),
	N_("Anders Carlsson (effect plugins)"),
	N_("Chun-Chung Chen (xfont patch)"),
	N_("Tim Ferguson (joystick plugin)"),
	N_("Ben Gertzfield"),
	N_("Vesa Halttunen"),
	N_("Logan Hanks"),
	N_("Eric L. Hernes (FreeBSD patches)"),
	N_("Ville Herva"),
 	N_("Ian 'Hixie' Hickson"),
	N_("higway (MMX)"),
	N_("Michael Hipp and others (MPG123 engine)"),
	N_("Olle Hallnas (compiling fixes)"),
	N_("Matti Hamalainen"),
	N_("David Jacoby"),
	N_("Osamu Kayasono (3DNow!/MMX)"),
	N_("Lyle B Kempler"),
	N_("J. Nick Koston (MikMod plugin)"),
	N_("Aaron Lehmann"),
	N_("Johan Levin (echo + stereo plugin)"),
	N_("Eric Lindvall"),
	N_("Colin Marquardt"),
	N_("Willem Monsuwe"),
	N_("Heikki Orsila"),
	N_("Gian-Carlo Pascutto"),
	N_("John Riddoch (Solaris plugin)"),
	N_("Josip Rodin"),
	N_("Pablo Saratxaga (i18n)"),
	N_("Carl van Schaik (pro logic plugin)"),
	N_("Joerg Schuler"),
	N_("Charles Sielski (irman plugin)"),
	N_("Espen Skoglund"),
	N_("Matthieu Sozeau (ALSA plugin)"),
	N_("Kimura Takuhiro (3DNow!)"),
	N_("Zinx Verituse"),
	N_("Ryan Weaver (RPMs among other things)"),
	N_("Chris Wilson"),
	N_("Dave Yearke"),
	N_("Stephan K. Zitz"),
	NULL,
 N_("Default skin:"),
 	N_("Leonard \"Blayde\" Tan"),
	N_("Robin Sylvestre (Equalizer and Playlist)"),
	N_("Thomas Nilsson (New titles and cleanups)"),
	NULL,
 N_("Homepage and Graphics:"),
	N_("Thomas Nilsson"),
	NULL,
 N_("Support and Docs:"),
	N_("Olle Hallnas"),
	NULL,
 N_("CoverViewerXP Plugin:"),
	N_("Eric \"Caligari\" Villani"),
	N_("camico"),
	N_("aweil@corest.com"),
	NULL, NULL};

static const char *xmms_classic_credit_text[] =
{
 N_("GTK 2 Port:"),
	N_("Oleg Pudeyev"),
	NULL,
 N_("GTK 4 Port:"),
	N_("Tuomo Tuunanen"),
	NULL,
 N_("Santa DJ Visualization:"),
	N_("Tuomo Tuunanen"),
	NULL, NULL};

static GtkWidget *credit_label(const gchar * text)
{
	GtkWidget *label = gtk_label_new(text);

	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_label_set_wrap(GTK_LABEL(label), TRUE);
	gtk_label_set_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR);
	return label;
}

static GtkWidget* generate_credit_list(const char *text[], gboolean sec_space)
{
	GtkWidget *grid, *scrollwin;
	int i = 0;
	int row = 0;

	grid = gtk_grid_new();
	gtk_grid_set_column_spacing(GTK_GRID(grid), 18);
	gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
	gtk_widget_set_hexpand(grid, TRUE);
	gtk_widget_set_margin_start(grid, 16);
	gtk_widget_set_margin_end(grid, 16);
	gtk_widget_set_margin_top(grid, 16);
	gtk_widget_set_margin_bottom(grid, 16);

	while (text[i])
	{
		GtkWidget *header, *names;

		header = gtk_label_new(gettext(text[i++]));
		gtk_label_set_xalign(GTK_LABEL(header), 1.0);
		gtk_widget_set_valign(header, GTK_ALIGN_START);
		gtk_widget_add_css_class(header, "heading");
		gtk_grid_attach(GTK_GRID(grid), header, 0, row, 1, 1);

		names = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
		gtk_widget_set_hexpand(names, TRUE);
		gtk_box_append(GTK_BOX(names),
			       credit_label(gettext(text[i++])));
		while (text[i])
			gtk_box_append(GTK_BOX(names),
				       credit_label(gettext(text[i++])));
		i++;
		if (text[i] && sec_space)
			gtk_widget_set_margin_bottom(names, 10);
		gtk_grid_attach(GTK_GRID(grid), names, 1, row, 1, 1);
		row++;
	}

	scrollwin = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrollwin),
				       GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrollwin), grid);
	gtk_widget_set_vexpand(scrollwin, TRUE);

	return scrollwin;
}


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
	GtkWidget *about_vbox, *about_stack, *about_switcher;
	GtkWidget *about_logo;
	GtkWidget *bbox, *close_btn;
	GtkWidget *label, *list;
	GtkEventController *keys;
	gchar *text;

	about_window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(about_window), _("About XMMS Classic"));
	gtk_window_set_default_size(GTK_WINDOW(about_window), 560, 560);
	gtk_widget_set_size_request(about_window, 440, 420);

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

	about_stack = gtk_stack_new();
	gtk_stack_set_transition_type(GTK_STACK(about_stack),
				      GTK_STACK_TRANSITION_TYPE_CROSSFADE);
	gtk_widget_set_vexpand(about_stack, TRUE);
	gtk_widget_set_margin_top(about_stack, 8);

	about_switcher = gtk_stack_switcher_new();
	gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(about_switcher),
				     GTK_STACK(about_stack));
	gtk_widget_set_halign(about_switcher, GTK_ALIGN_CENTER);
	gtk_widget_set_margin_top(about_switcher, 4);
	gtk_box_append(GTK_BOX(about_vbox), about_switcher);

	list = generate_credit_list(credit_text, TRUE);
	gtk_stack_add_titled(GTK_STACK(about_stack), list, "credits",
			     _("XMMS 1.2.11 Credits"));

	list = generate_credit_list(xmms_classic_credit_text, TRUE);
	gtk_stack_add_titled(GTK_STACK(about_stack), list,
			     "xmms-classic-credits",
			     _("XMMS Classic Credits"));

	gtk_stack_set_visible_child_name(GTK_STACK(about_stack), "credits");

	gtk_box_append(GTK_BOX(about_vbox), about_stack);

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
