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
#include "xmms.h"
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
	NULL, NULL};

static const char *translators[] =
{
 N_("Afrikaans:"),
	N_("Schalk W. Cronje"), NULL,
 N_("Albanian:"),
	N_("Naim Daka"), NULL,
 N_("Azerbaijani:"),
	N_("Metin Amiroff"),
	N_("Vasif Ismailoglu"), NULL,
 N_("Basque:"),
	N_("Inigo Salvador Azurmendi"), NULL,
 N_("Belarusian:"),
	N_("Smaliakou Zmicer"), NULL,
 N_("Bosnian:"),
	N_("Amila Akagic"),
	N_("Grabovica Eldin"), N_("Vedran Ljubovic"), NULL,
 N_("Brazilian Portuguese:"),
	N_("Juan Carlos Castro y Castro"), NULL,
 N_("Bulgarian:"),
	N_("Boyan Ivanov"), N_("Yovko D. Lambrev"), NULL,
 N_("Catalan:"),
	N_("Albert Astals Cid"), N_("Quico Llach"), N_("Jordi Mallach"), NULL,
 N_("Chinese:"),
	N_("Chun-Chung Chen"), N_("Jouston Huang"), N_("Andrew Lee"),
	N_("Chih-Wei Huang"), N_("Shiyu Tang"), N_("Danny Zeng"), NULL,
 N_("Croatian:"),
	N_("Vlatko Kosturjak"), N_("Vladimir Vuksan"), NULL,
 N_("Czech:"),
	N_("Vladimir Marek"),
	N_("Radek Vybiral"), NULL,
 N_("Danish:"),
	N_("Nikolaj Berg Amondsen"), N_("Troels Liebe Bentsen"),
	N_("Kenneth Christiansen"), N_("Keld Simonsen"), NULL,
 N_("Dutch:"),
	N_("Jorn Baayen"), N_("Bart Coppens"), N_("Wilmer van der Gaast"),
	N_("Tom Laermans"), NULL,
 N_("Esperanto:"),
	N_("D. Dale Gulledge"), NULL,
 N_("Estonian:"),
	N_("Marek Laane"), NULL,
 N_("Finnish:"),
	N_("Thomas Backlund"), N_("Matias Griese"), NULL,
 N_("French:"),
	N_("Arnaud Boissinot"), N_("Eric Fernandez-Bellot"), NULL,
 N_("Galician:"),
	N_("Alberto Garcia"),
	N_("David Fernandez Vaamonde"), NULL,
 N_("Georgian:"),
	N_("Aiet Kolkhi"), NULL,
 N_("German:"),
	N_("Colin Marquardt"), N_("Stefan Siegel"), NULL,
 N_("Greek:"),
	N_("Kyritsis Athanasios"), NULL,
 N_("Hungarian:"),
	N_("Arpad Biro"), NULL,
 N_("Indonesian:"),
	N_("Budi Rachmanto"), NULL,
 N_("Irish:"),
	N_("Alastair McKinstry"), NULL,
 N_("Italian:"),
	N_("Paolo Lorenzin"), N_("Daniele Pighin"), NULL,
 N_("Japanese:"),
	N_("Hiroshi Takekawa"), NULL,
 N_("Korean:"),
	N_("Jaegeum Choe"), N_("Sang-Jin Hwang"), N_("Byeong-Chan Kim"),
	N_("Man-Yong Lee"), NULL,
 N_("Lithuanian:"),
	N_("Gediminas Paulauskas"), NULL,
 N_("Latvian:"),
	N_("Juris Kudins"),
	N_("Vitauts Stochka"), NULL,
 N_("Malay:"),
	N_("Muhammad Najmi Ahmad Zabidi"), NULL,
 N_("Norwegian:"),
	N_("Andreas Bergstrom"),
	N_("Terje Bjerkelia"), N_("Haavard Kvaalen"), N_("Roy-Magne Mo"),
	N_("Espen Skoglund"), NULL,
 N_("Polish:"),
	N_("Grzegorz Kowal"), NULL,
 N_("Portuguese:"),
	N_("Jorge Costa"), NULL,
 N_("Romanian:"),
	N_("Florin Grad"),
	N_("Misu Moldovan"), NULL,
 N_("Russian:"),
	N_("Valek Filippov"), N_("Alexandr P. Kovalenko"),
	N_("Maxim Koshelev"), N_("Aleksey Smirnov"), NULL,
 N_("Serbian:"),
	N_("Tomislav Jankovic"), NULL,
 N_("Slovak:"),
	N_("Pavol Cvengros"), NULL,
 N_("Slovenian:"),
	N_("Tadej Panjtar"), N_("Tomas Hornocek"), N_("Jan Matis"), NULL,
 N_("Spanish:"),
	N_("Fabian Mandelbaum"), N_("Jordi Mallach"),
	N_("Juan Manuel Garcia Molina"), NULL,
 N_("Swedish:"),
	N_("David Hedbor"), N_("Olle Hallnas"),
	N_("Thomas Nilsson"), N_("Christian Rose"), N_("Fuad Sabanovic"), NULL,
 N_("Tajik:"),
	N_("Roger Kovacs"), N_("Dilshod Marupov"), NULL,
 N_("Thai:"),
	N_("Pramote Khuwijitjaru"), N_("Supphachoke Suntiwichaya"), NULL,
 N_("Turkish:"),
	N_("Nazmi Savga"),
	N_("Omer Fadil Usta"), NULL,
 N_("Ukrainian:"),
	N_("Dmytro Koval'ov"), NULL,
 N_("Uzbek:"),
	N_("Mashrab Kuvatov"), NULL,
 N_("Vietnamese:"),
	N_("Trinh Minh Thanh"), NULL,
 N_("Walloon:"),
	N_("Lucyin Mahin"), N_("Pablo Saratxaga"), NULL,
 N_("Welsh:"),
	N_("Rhoslyn Prys"), NULL,
	NULL
};

static void credit_list_append(GtkWidget * list, const gchar * left,
			       const gchar * right)
{
	GtkWidget *row, *box, *label;

	row = gtk_list_box_row_new();
	box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	label = gtk_label_new(left);
	gtk_label_set_xalign(GTK_LABEL(label), 1.0);
	gtk_box_append(GTK_BOX(box), label);
	label = gtk_label_new(right);
	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_widget_set_hexpand(label, TRUE);
	gtk_box_append(GTK_BOX(box), label);
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
	gtk_list_box_append(GTK_LIST_BOX(list), row);
}

static GtkWidget* generate_credit_list(const char *text[], gboolean sec_space)
{
	GtkWidget *list, *scrollwin;
	int i = 0;

	list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);

	while (text[i])
	{
		const gchar *left, *right;

		left = gettext(text[i++]);
		right = gettext(text[i++]);
		credit_list_append(list, left, right);
		while (text[i])
		{
			right = gettext(text[i++]);
			credit_list_append(list, "", right);
		}
		i++;
		if (text[i] && sec_space)
			credit_list_append(list, "", "");
	}

	scrollwin = gtk_scrolled_window_new();
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrollwin),
				       GTK_POLICY_NEVER, GTK_POLICY_ALWAYS);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scrollwin), list);
	gtk_widget_set_margin_start(scrollwin, 10);
	gtk_widget_set_margin_end(scrollwin, 10);
	gtk_widget_set_margin_top(scrollwin, 10);
	gtk_widget_set_margin_bottom(scrollwin, 10);
	gtk_widget_set_size_request(scrollwin, -1, 120);

	return scrollwin;
}


static void about_destroyed(GtkWidget * widget, gpointer data)
{
	*(GtkWidget **) data = NULL;
}

void show_about_window(void)
{
	static GtkWidget *about_window = NULL;
	static GdkTexture *xmms_logo_texture = NULL;

	GtkWidget *about_vbox, *about_notebook;
	GtkWidget *about_credits_logo_box, *about_credits_logo_frame;
	GtkWidget *about_credits_logo;
	GtkWidget *bbox, *close_btn;
	GtkWidget *label, *list;
	gchar *text;

	if (about_window)
		return;

	about_window = gtk_window_new();
	gtk_window_set_title(GTK_WINDOW(about_window), _("About XMMS Classic"));
	g_signal_connect(about_window, "destroy",
			 G_CALLBACK(about_destroyed), &about_window);
	widget_connect_key(about_window, util_dialog_keypress_cb, NULL);

	about_vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
	gtk_widget_set_margin_start(about_vbox, 10);
	gtk_widget_set_margin_end(about_vbox, 10);
	gtk_widget_set_margin_top(about_vbox, 10);
	gtk_widget_set_margin_bottom(about_vbox, 10);
	gtk_window_set_child(GTK_WINDOW(about_window), about_vbox);

	if (!xmms_logo_texture)
		xmms_logo_texture = gdk_texture_new_for_pixbuf(
			gdk_pixbuf_new_from_xpm_data((const char **) xmms_logo));

	about_credits_logo_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_box_set_homogeneous(GTK_BOX(about_credits_logo_box), TRUE);
	gtk_box_append(GTK_BOX(about_vbox), about_credits_logo_box);

	about_credits_logo_frame = gtk_frame_new(NULL);
	gtk_box_append(GTK_BOX(about_credits_logo_box),
		       about_credits_logo_frame);

	about_credits_logo = gtk_image_new_from_paintable(
		GDK_PAINTABLE(xmms_logo_texture));
	gtk_frame_set_child(GTK_FRAME(about_credits_logo_frame),
			    about_credits_logo);

	text = g_strdup_printf(_("XMMS Classic %s - Cross platform multimedia player"),
			       VERSION);
	label = gtk_label_new(text);
	g_free(text);

	gtk_box_append(GTK_BOX(about_vbox), label);

	label = gtk_label_new(_("Copyright (C) 1997-2004 4Front Technologies "
				"and The XMMS Team"));
	gtk_box_append(GTK_BOX(about_vbox), label);

	about_notebook = gtk_notebook_new();
	gtk_box_append(GTK_BOX(about_vbox), about_notebook);
	gtk_widget_set_vexpand(about_notebook, TRUE);

	list = generate_credit_list(credit_text, TRUE);

	gtk_notebook_append_page(GTK_NOTEBOOK(about_notebook), list,
				 gtk_label_new(_("Credits")));

	list = generate_credit_list(translators, FALSE);

	gtk_notebook_append_page(GTK_NOTEBOOK(about_notebook), list,
				 gtk_label_new(_("Translators")));

	bbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 5);
	gtk_box_set_homogeneous(GTK_BOX(bbox), TRUE);
	gtk_widget_set_halign(bbox, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(about_vbox), bbox);

	close_btn = gtk_button_new_with_label(_("Close"));
	g_signal_connect_swapped(close_btn, "clicked",
				 G_CALLBACK(gtk_window_destroy), about_window);
	gtk_box_append(GTK_BOX(bbox), close_btn);
	gtk_window_set_default_widget(GTK_WINDOW(about_window), close_btn);

	gtk_window_present(GTK_WINDOW(about_window));
}
