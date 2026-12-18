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

#include "config.h"
#include "i18n.h"
#include "xmms_logo.xpm"

#define CONTRIBUTORS_URL \
	"https://github.com/xmms-classic/xmms-classic/blob/main/CONTRIBUTORS.md"

GtkWidget *prefs_about_page_new(void)
{
	GtkWidget *vbox, *about_logo, *label;
	GdkTexture *xmms_logo_texture;
	gchar *text;

	vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_valign(vbox, GTK_ALIGN_CENTER);
	gtk_widget_set_halign(vbox, GTK_ALIGN_CENTER);

	xmms_logo_texture = gdk_texture_new_for_pixbuf(
		gdk_pixbuf_new_from_xpm_data((const char **) xmms_logo));
	about_logo = gtk_image_new_from_paintable(
		GDK_PAINTABLE(xmms_logo_texture));
	g_object_unref(xmms_logo_texture);
	gtk_image_set_pixel_size(GTK_IMAGE(about_logo), 96);
	gtk_box_append(GTK_BOX(vbox), about_logo);

	text = g_strdup_printf(_("XMMS Classic %s"), VERSION);
	label = gtk_label_new(text);
	g_free(text);
	gtk_widget_add_css_class(label, "title-1");
	gtk_box_append(GTK_BOX(vbox), label);

	label = gtk_label_new(_("Linux multimedia player"));
	gtk_box_append(GTK_BOX(vbox), label);

	text = g_strdup_printf(
		_("See the <a href=\"%s\">contributors</a> on GitHub."),
		CONTRIBUTORS_URL);
	label = gtk_label_new(NULL);
	gtk_label_set_markup(GTK_LABEL(label), text);
	g_free(text);
	gtk_widget_set_margin_top(label, 8);
	gtk_box_append(GTK_BOX(vbox), label);

	return vbox;
}
