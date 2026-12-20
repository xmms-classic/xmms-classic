/*  XMMS - Cross-platform multimedia player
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
#include <strings.h>

#include "xmms.h"

#include "eq_presets_dialog_internal.h"

static GSourceFunc group_list_changed;

void eqpresets_group_list_set_changed(GSourceFunc changed)
{
	group_list_changed = changed;
}

const gchar *eqpresets_group_list_row_kind(GtkListBoxRow * row)
{
	if (!row)
		return NULL;
	return g_object_get_data(G_OBJECT(row), "row-kind");
}

static void group_list_notify(void)
{
	if (group_list_changed)
		group_list_changed(NULL);
}

static void group_list_motion_enter(GtkEventController * controller,
				    gdouble x, gdouble y, gpointer data)
{
	(void) controller;
	(void) x;
	(void) y;

	gtk_widget_add_css_class(GTK_WIDGET(data), "drop-hover");
}

static void group_list_motion_leave(GtkEventController * controller,
				    gpointer data)
{
	(void) controller;

	gtk_widget_remove_css_class(GTK_WIDGET(data), "drop-hover");
}

static gboolean group_list_drop(GtkDropTarget * target, const GValue * value,
				gdouble x, gdouble y, gpointer data)
{
	GtkWidget *row = gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(target));
	const gchar *name;
	const gchar *group;

	(void) x;
	(void) y;
	(void) data;

	if (!G_VALUE_HOLDS_STRING(value))
		return FALSE;
	name = g_value_get_string(value);
	if (!name || !name[0])
		return FALSE;
	group = g_object_get_data(G_OBJECT(row), "row-group");
	eqp_store_set_group(g_object_get_data(G_OBJECT(target), "store"),
			    name, group);
	group_list_notify();

	return TRUE;
}

GtkWidget *eqpresets_row_label(const gchar * text)
{
	GtkWidget *label = gtk_label_new(text);

	gtk_label_set_xalign(GTK_LABEL(label), 0.0);
	gtk_label_set_wrap(GTK_LABEL(label), TRUE);
	gtk_label_set_wrap_mode(GTK_LABEL(label), PANGO_WRAP_WORD_CHAR);
	gtk_widget_set_margin_start(label, 8);
	gtk_widget_set_margin_end(label, 8);
	gtk_widget_set_margin_top(label, 3);
	gtk_widget_set_margin_bottom(label, 3);
	return label;
}

static GtkWidget *group_list_row(GtkListBox * listbox, const gchar * text,
				 const gchar * kind, const gchar * group)
{
	GtkWidget *row, *label = eqpresets_row_label(text);
	gboolean header = g_str_equal(kind, "group");

	if (header)
		gtk_widget_add_css_class(label, "heading");
	else
		gtk_widget_set_margin_start(label, 28);
	row = gtk_list_box_row_new();
	gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
	gtk_list_box_row_set_activatable(GTK_LIST_BOX_ROW(row), !header);
	g_object_set_data_full(G_OBJECT(row), "row-kind", g_strdup(kind),
			       g_free);
	if (group)
		g_object_set_data_full(G_OBJECT(row), "row-group",
				       g_strdup(group), g_free);
	gtk_list_box_append(listbox, row);

	return row;
}

static void group_list_preset_row(GtkListBox * listbox, const gchar * name)
{
	GtkWidget *row = group_list_row(listbox, name, "preset", NULL);
	GtkDragSource *source = gtk_drag_source_new();
	GdkContentProvider *content =
		gdk_content_provider_new_typed(G_TYPE_STRING, name);

	gtk_drag_source_set_actions(source, GDK_ACTION_MOVE);
	gtk_drag_source_set_content(source, content);
	g_object_unref(content);
	gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(source));
}

static void group_list_header_row(GtkListBox * listbox, const gchar * text,
				  const gchar * group, EqPresetStore * store)
{
	GtkWidget *row = group_list_row(listbox, text, "group", group);
	GtkDropTarget *target = gtk_drop_target_new(G_TYPE_STRING,
						    GDK_ACTION_MOVE);
	GtkEventController *motion = gtk_drop_controller_motion_new();

	g_object_set_data(G_OBJECT(target), "store", store);
	g_signal_connect(target, "drop", G_CALLBACK(group_list_drop), NULL);
	gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(target));

	g_signal_connect(motion, "enter", G_CALLBACK(group_list_motion_enter),
			 row);
	g_signal_connect(motion, "leave", G_CALLBACK(group_list_motion_leave),
			 row);
	gtk_widget_add_controller(row, GTK_EVENT_CONTROLLER(motion));
}

static gint group_list_name_cmp(gconstpointer a, gconstpointer b)
{
	return strcasecmp(((const EqPreset *) a)->name,
			  ((const EqPreset *) b)->name);
}

void eqpresets_group_list_fill(GtkListBox * listbox, EqPresetStore * store)
{
	GList *presets = g_list_copy((GList *) eqp_store_list(store, FALSE));
	GList *groups, *gnode, *node;
	gboolean ungrouped = FALSE;

	presets = g_list_sort(presets, group_list_name_cmp);

	groups = eqp_store_groups(store);
	for (gnode = groups; gnode; gnode = g_list_next(gnode))
	{
		group_list_header_row(listbox, gnode->data, gnode->data,
				      store);
		for (node = presets; node; node = g_list_next(node))
		{
			EqPreset *preset = node->data;

			if (eqp_group_matches(preset, gnode->data))
				group_list_preset_row(listbox, preset->name);
		}
	}
	g_list_free_full(groups, g_free);

	for (node = presets; node; node = g_list_next(node))
	{
		EqPreset *preset = node->data;

		if (preset->group)
			continue;
		if (!ungrouped)
		{
			ungrouped = TRUE;
			group_list_header_row(listbox, _("Ungrouped"), NULL,
					      store);
		}
		group_list_preset_row(listbox, preset->name);
	}
	g_list_free(presets);
}

GMenu *eqpresets_group_list_move_menu(const EqPresetStore * store)
{
	GMenu *menu, *section;
	GList *groups, *node;

	menu = g_menu_new();
	section = g_menu_new();
	groups = eqp_store_groups(store);
	for (node = groups; node; node = g_list_next(node))
	{
		GMenuItem *item = g_menu_item_new(node->data, NULL);

		g_menu_item_set_action_and_target(item, "mg.move", "s",
						  (const gchar *) node->data);
		g_menu_append_item(section, item);
		g_object_unref(item);
	}
	g_list_free_full(groups, g_free);
	{
		GMenuItem *item = g_menu_item_new(_("Ungrouped"), NULL);

		g_menu_item_set_action_and_target(item, "mg.move", "s", "");
		g_menu_append_item(section, item);
		g_object_unref(item);
	}
	g_menu_append_section(menu, NULL, G_MENU_MODEL(section));
	g_object_unref(section);

	section = g_menu_new();
	{
		GMenuItem *item = g_menu_item_new(_("New group"),
						  "mg.move-new");

		g_menu_append_item(section, item);
		g_object_unref(item);
	}
	g_menu_append_section(menu, NULL, G_MENU_MODEL(section));
	g_object_unref(section);

	return menu;
}
