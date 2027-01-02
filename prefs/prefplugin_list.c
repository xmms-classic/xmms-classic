/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "prefplugin_private.h"

#include "i18n.h"

static gboolean source_has_enable(const PrefPluginOps *ops)
{
	return ops->has_enable && ops->enabled &&
	       (ops->set_enabled || ops->set_enabled_async);
}
static gboolean page_has_enable(PrefPluginPage *page)
{
	guint i;

	for (i = 0; i < page->n_sources; i++)
		if (source_has_enable(page->sources[i]))
			return TRUE;
	return FALSE;
}
gboolean prefplugin_page_has_type_column(PrefPluginPage *page)
{
	guint i;

	for (i = 0; i < page->n_sources; i++)
	{
		const gchar *label = page->sources[i]->type_label;

		if (label && label[0])
			return TRUE;
	}
	return FALSE;
}
void prefplugin_page_add_type_header(PrefPluginPage *page, GtkWidget *vbox)
{
	GtkWidget *header;
	GtkWidget *name;
	GtkWidget *type;

	if (!page || !vbox || !prefplugin_page_has_type_column(page))
		return;
	header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	name = gtk_label_new(_("Plugin"));
	gtk_label_set_xalign(GTK_LABEL(name), 0.0);
	gtk_widget_set_hexpand(name, TRUE);
	gtk_widget_add_css_class(name, "dim-label");
	gtk_box_append(GTK_BOX(header), name);
	type = gtk_label_new(_("Type"));
	gtk_label_set_xalign(GTK_LABEL(type), 0.0);
	gtk_widget_add_css_class(type, "dim-label");
	if (page->type_group)
		gtk_size_group_add_widget(page->type_group, type);
	gtk_box_append(GTK_BOX(header), type);
	if (page_has_enable(page))
	{
		GtkWidget *spacer = gtk_label_new("");

		if (page->enable_group)
			gtk_size_group_add_widget(page->enable_group, spacer);
		gtk_box_append(GTK_BOX(header), spacer);
	}
	gtk_widget_set_margin_start(header, 6);
	gtk_widget_set_margin_end(header, 6);
	gtk_widget_set_margin_top(header, 0);
	gtk_widget_set_margin_bottom(header, 0);
	gtk_box_append(GTK_BOX(vbox), header);
}
static gchar *plugin_label(const PrefPluginOps *ops, gpointer plugin)
{
	if (!ops || !ops->description)
		return g_strdup("");
	return ops->description(plugin);
}
static void row_enable_toggled(GtkCheckButton *button, gpointer data)
{
	PrefPluginPage *page = data;
	const PrefPluginOps *ops;
	gint index;
	gint local;

	if (page->updating)
		return;
	index = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button),
						  "prefplugin-index"));
	if (index < 0)
		return;
	ops = prefplugin_page_source_for_index(page, index, &local);
	if (!ops || (!ops->set_enabled && !ops->set_enabled_async))
		return;
	if (ops->set_enabled_async)
	{
		prefplugin_page_start_set_enabled(page, index,
			gtk_check_button_get_active(button));
		return;
	}
	g_object_ref(button);
	ops->set_enabled(local, gtk_check_button_get_active(button));
	prefplugin_page_refresh(page);
	g_object_unref(button);
}
static void clear_rows(GtkListBox *list)
{
	GtkListBoxRow *row;

	while ((row = gtk_list_box_get_row_at_index(list, 0)) != NULL)
		gtk_list_box_remove(list, GTK_WIDGET(row));
}
static void append_row(PrefPluginPage *page, const PrefPluginOps *ops,
		       const gchar *text, gint index, gint local_index)
{
	GtkListBox *list = GTK_LIST_BOX(page->list);
	GtkWidget *row = gtk_list_box_row_new();
	GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	GtkWidget *label = gtk_label_new(text);

	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
	gtk_widget_set_hexpand(label, TRUE);
	gtk_box_append(GTK_BOX(hbox), label);
	if (prefplugin_page_has_type_column(page))
	{
		const gchar *type = ops->type_label ? _(ops->type_label) : "";
		GtkWidget *type_label = gtk_label_new(type);

		gtk_label_set_xalign(GTK_LABEL(type_label), 0.0);
		gtk_widget_add_css_class(type_label, "dim-label");
		if (ops->type_tooltip && ops->type_tooltip[0])
			gtk_widget_set_tooltip_text(type_label,
						    _(ops->type_tooltip));
		if (page->type_group)
			gtk_size_group_add_widget(page->type_group, type_label);
		gtk_box_append(GTK_BOX(hbox), type_label);
	}
	if (source_has_enable(ops))
	{
		GtkWidget *enable =
			gtk_check_button_new_with_label(_("Enabled"));

		gtk_widget_set_valign(enable, GTK_ALIGN_CENTER);
		gtk_widget_set_tooltip_text(enable, _("Enable this plugin"));
		gtk_check_button_set_active(GTK_CHECK_BUTTON(enable),
					    ops->enabled(local_index));
		g_object_set_data(G_OBJECT(enable), "prefplugin-index",
				  GINT_TO_POINTER(index));
		g_signal_connect(enable, "toggled",
				 G_CALLBACK(row_enable_toggled), page);
		if (page->enable_group)
			gtk_size_group_add_widget(page->enable_group, enable);
		gtk_box_append(GTK_BOX(hbox), enable);
	}
	gtk_widget_set_margin_start(hbox, 6);
	gtk_widget_set_margin_end(hbox, 6);
	gtk_widget_set_margin_top(hbox, 4);
	gtk_widget_set_margin_bottom(hbox, 4);
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), hbox);
	gtk_list_box_append(list, row);
}
void prefplugin_page_refresh_list(PrefPluginPage *page)
{
	GtkAdjustment *adjustment;
	gdouble position;
	gint selected = page->selected;
	gint count = 0;
	guint i;

	adjustment = gtk_scrolled_window_get_vadjustment
		(GTK_SCROLLED_WINDOW(page->scroller));
	position = gtk_adjustment_get_value(adjustment);
	page->updating = TRUE;
	clear_rows(GTK_LIST_BOX(page->list));
	for (i = 0; i < page->n_sources; i++)
	{
		const PrefPluginOps *ops = page->sources[i];
		GList *node;
		gint local = 0;

		if (!ops->list)
			continue;
		for (node = ops->list(); node; node = node->next, local++)
		{
			gchar *text = plugin_label(ops, node->data);

			append_row(page, ops, text, count, local);
			g_free(text);
			count++;
		}
	}
	page->selected = (selected >= 0 && selected < count) ? selected : -1;
	if (page->selected >= 0)
		gtk_list_box_select_row(GTK_LIST_BOX(page->list),
			gtk_list_box_get_row_at_index(GTK_LIST_BOX(page->list),
						      page->selected));
	gtk_adjustment_set_value(adjustment, position);
	page->updating = FALSE;
}
void prefplugin_page_refresh_dropdown(PrefPluginPage *page)
{
	const PrefPluginOps *ops = page->ops;
	GtkStringList *model;
	GList *node;
	gint count = 0;
	gint selected = page->selected;
	gboolean clean = page->baseline < 0 ||
		page->selected == page->baseline;

	if (clean && ops->current)
		selected = ops->current();
	page->updating = TRUE;
	model = gtk_string_list_new(NULL);
	for (node = ops->list(); node; node = node->next)
	{
		gchar *text = plugin_label(ops, node->data);

		gtk_string_list_append(model, text);
		g_free(text);
		count++;
	}
	gtk_drop_down_set_model(GTK_DROP_DOWN(page->dropdown),
				G_LIST_MODEL(model));
	g_object_unref(model);
	if (selected < 0 || selected >= count)
	{
		gtk_drop_down_set_selected(GTK_DROP_DOWN(page->dropdown),
					   count > 0 ? 0 :
					   GTK_INVALID_LIST_POSITION);
		page->selected = count > 0 ? 0 : -1;
	}
	else
	{
		gtk_drop_down_set_selected(GTK_DROP_DOWN(page->dropdown),
					   selected);
		page->selected = selected;
	}
	if (clean)
		page->baseline = page->selected;
	page->updating = FALSE;
}
