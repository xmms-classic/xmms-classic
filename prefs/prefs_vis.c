/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "prefs_vis.h"

#include "i18n.h"

struct PrefsVisPage
{
	GtkWidget *root;
	PrefPluginPage *page;
	GtkWidget *hint;
	GtkWidget *configure;
	GtkWidget *about;
};

static void update_actions(PrefsVisPage *page)
{
	gboolean selected = page->page &&
			    prefplugin_page_selected(page->page) >= 0;

	gtk_widget_set_sensitive(page->configure,
				 selected &&
				 prefplugin_page_can_configure(page->page));
	gtk_widget_set_sensitive(page->about,
				 selected &&
				 prefplugin_page_can_about(page->page));
	gtk_widget_set_visible(page->hint, !selected);
}

static void selection_changed(PrefPluginPage *source, gpointer data)
{
	(void) source;
	update_actions(data);
}

static void configure_clicked(GtkButton *button, gpointer data)
{
	PrefsVisPage *page = data;

	(void) button;
	if (page->page)
		prefplugin_page_configure_selected(page->page);
}

static void about_clicked(GtkButton *button, gpointer data)
{
	PrefsVisPage *page = data;

	(void) button;
	if (page->page)
		prefplugin_page_about_selected(page->page);
}

static GtkWidget *action_button(const gchar *label, GCallback callback,
				gpointer data)
{
	GtkWidget *button = gtk_button_new_with_label(label);

	g_signal_connect(button, "clicked", callback, data);
	return button;
}

static GtkWidget *action_row(PrefsVisPage *page)
{
	GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
	GtkWidget *buttons = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);

	page->hint = gtk_label_new(
		_("Select a plugin to configure it or view details."));
	gtk_label_set_xalign(GTK_LABEL(page->hint), 0.0);
	gtk_label_set_ellipsize(GTK_LABEL(page->hint), PANGO_ELLIPSIZE_END);
	gtk_widget_set_hexpand(page->hint, TRUE);
	gtk_widget_add_css_class(page->hint, "dim-label");
	gtk_box_append(GTK_BOX(row), page->hint);
	gtk_widget_set_hexpand(buttons, TRUE);
	gtk_widget_set_halign(buttons, GTK_ALIGN_END);
	page->configure = action_button(_("Configure"),
					G_CALLBACK(configure_clicked), page);
	gtk_box_append(GTK_BOX(buttons), page->configure);
	page->about = action_button(_("About"),
				    G_CALLBACK(about_clicked), page);
	gtk_box_append(GTK_BOX(buttons), page->about);
	gtk_box_append(GTK_BOX(row), buttons);
	return row;
}

PrefsVisPage *prefs_vis_page_new(const PrefPluginOps *vis_ops,
				 const PrefPluginOps *client_ops)
{
	PrefsVisPage *page = g_new0(PrefsVisPage, 1);
	const PrefPluginOps *sources[2] = { vis_ops, client_ops };

	page->page = prefplugin_page_new_sources(sources, 2);
	page->root = prefplugin_page_widget(page->page);
	gtk_widget_set_vexpand(page->root, TRUE);
	prefplugin_page_append_footer(page->page, action_row(page));
	prefplugin_page_set_selection_changed(page->page, selection_changed,
					      page);
	g_object_set_data_full(G_OBJECT(page->root), "prefs-vis-page", page,
			       g_free);
	update_actions(page);
	return page;
}

GtkWidget *prefs_vis_page_widget(PrefsVisPage *page)
{
	return page->root;
}

void prefs_vis_page_set_visible(PrefsVisPage *page, gboolean visible)
{
	prefplugin_page_set_visible(page->page, visible);
}

void prefs_vis_page_set_poll_enabled(PrefsVisPage *page, gboolean enabled)
{
	prefplugin_page_set_poll_enabled(page->page, enabled);
}

void prefs_vis_page_refresh(PrefsVisPage *page)
{
	prefplugin_page_refresh(page->page);
	update_actions(page);
}
