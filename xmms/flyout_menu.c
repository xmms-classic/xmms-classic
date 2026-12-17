/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <string.h>

#include "util_menu.h"

#define UTIL_MENU_HOVER_DELAY_MS 200

typedef struct UtilFlyoutLevel UtilFlyoutLevel;

typedef struct
{
	UtilFlyoutLevel *level;
	gchar *action_name;
	GVariant *target;
	GMenuModel *submenu;
} UtilFlyoutRow;

struct UtilFlyoutLevel
{
	GtkWidget *popover;
	GtkWidget *box;
	GActionGroup *actions;
	UtilFlyoutLevel *root;
	UtilFlyoutLevel *child;
	GtkWidget *trigger_button;
	GtkWidget *hover_button;
	guint hover_tag;
	gboolean has_rows;
	gboolean separator_pending;
};

static void util_flyout_cancel_hover(UtilFlyoutLevel *level)
{
	if (level->hover_tag)
		g_source_remove(level->hover_tag);
	level->hover_tag = 0;
	level->hover_button = NULL;
}

static void util_flyout_cancel_timers(UtilFlyoutLevel *level)
{
	util_flyout_cancel_hover(level);
	if (level->child)
		util_flyout_cancel_timers(level->child);
}

static void util_flyout_destroy_children(UtilFlyoutLevel *level)
{
	UtilFlyoutLevel *child = level->child;

	if (!child)
		return;
	level->child = NULL;
	util_flyout_cancel_timers(child);
	util_flyout_destroy_children(child);
	gtk_popover_popdown(GTK_POPOVER(child->popover));
	gtk_widget_unparent(child->popover);
}

static void util_flyout_dismiss(UtilFlyoutLevel *root)
{
	util_flyout_cancel_timers(root);
	util_flyout_destroy_children(root);
	gtk_popover_popdown(GTK_POPOVER(root->popover));
}

static void util_flyout_level_free(gpointer data)
{
	UtilFlyoutLevel *level = data;

	if (level->hover_tag)
		g_source_remove(level->hover_tag);
	g_free(level);
}

static void util_flyout_root_hide(GtkWidget *widget, gpointer data)
{
	UtilFlyoutLevel *root = data;

	(void) widget;
	util_flyout_cancel_timers(root);
	util_flyout_destroy_children(root);
}

static void util_flyout_close_child(UtilFlyoutLevel *level)
{
	util_flyout_destroy_children(level);
}

static void util_flyout_row_free(gpointer data)
{
	UtilFlyoutRow *row = data;

	g_free(row->action_name);
	if (row->target)
		g_variant_unref(row->target);
	if (row->submenu)
		g_object_unref(row->submenu);
	g_free(row);
}

static void util_flyout_open_child(UtilFlyoutLevel *level, GtkWidget *button,
				   GMenuModel *model);

static gboolean util_flyout_hover_open(gpointer data)
{
	UtilFlyoutLevel *level = data;
	GtkWidget *button = level->hover_button;
	UtilFlyoutRow *row;

	level->hover_tag = 0;
	level->hover_button = NULL;
	if (!button || !gtk_widget_get_visible(level->popover))
		return G_SOURCE_REMOVE;
	row = g_object_get_data(G_OBJECT(button), "xmms-flyout-row");
	if (row && row->submenu)
		util_flyout_open_child(level, button, row->submenu);
	return G_SOURCE_REMOVE;
}

static void util_flyout_row_enter(GtkEventControllerMotion *controller,
				  gdouble x, gdouble y, gpointer data)
{
	GtkWidget *widget = gtk_event_controller_get_widget(
		GTK_EVENT_CONTROLLER(controller));
	UtilFlyoutRow *row = g_object_get_data(G_OBJECT(widget),
					       "xmms-flyout-row");
	UtilFlyoutLevel *level;

	(void) x;
	(void) y;
	(void) data;
	if (!row)
		return;
	level = row->level;
	util_flyout_cancel_hover(level);
	if (!gtk_widget_get_visible(level->popover))
		return;
	if (row->submenu)
	{
		if (level->child && level->child->trigger_button == widget)
			return;
		level->hover_button = widget;
		level->hover_tag = g_timeout_add(UTIL_MENU_HOVER_DELAY_MS,
						 util_flyout_hover_open, level);
	}
	else
		util_flyout_close_child(level);
}

static void util_flyout_row_leave(GtkEventControllerMotion *controller,
				  gpointer data)
{
	GtkWidget *widget = gtk_event_controller_get_widget(
		GTK_EVENT_CONTROLLER(controller));
	UtilFlyoutRow *row = g_object_get_data(G_OBJECT(widget),
					       "xmms-flyout-row");

	(void) data;
	if (row && row->level->hover_button == widget)
		util_flyout_cancel_hover(row->level);
}

static const gchar *util_flyout_action_name(GActionGroup *actions,
					    const gchar *action);

static void util_flyout_row_clicked(GtkButton *button, gpointer data)
{
	UtilFlyoutRow *row = data;
	UtilFlyoutLevel *level = row->level;

	if (row->submenu)
	{
		util_flyout_cancel_hover(level);
		util_flyout_open_child(level, GTK_WIDGET(button), row->submenu);
		return;
	}
	if (row->action_name && level->actions)
	{
		const gchar *name = util_flyout_action_name(level->actions,
							    row->action_name);

		if (g_action_group_has_action(level->actions, name))
			g_action_group_activate_action(level->actions, name,
						       row->target);
	}
	util_flyout_dismiss(level->root);
}

static const gchar *util_flyout_action_name(GActionGroup *actions,
					    const gchar *action)
{
	const gchar *dot;

	if (!actions || !action)
		return action;
	if (g_action_group_has_action(actions, action))
		return action;
	dot = strchr(action, '.');
	if (dot && g_action_group_has_action(actions, dot + 1))
		return dot + 1;
	return action;
}

static void util_flyout_add_row(UtilFlyoutLevel *level, GtkWidget *row)
{
	if (level->separator_pending && level->has_rows)
	{
		GtkWidget *separator =
			gtk_separator_new(GTK_ORIENTATION_HORIZONTAL);

		gtk_widget_set_margin_top(separator, 4);
		gtk_widget_set_margin_bottom(separator, 4);
		gtk_box_append(GTK_BOX(level->box), separator);
	}
	level->separator_pending = FALSE;
	level->has_rows = TRUE;
	gtk_box_append(GTK_BOX(level->box), row);
}

static GtkWidget *util_flyout_button(UtilFlyoutLevel *level,
				     const gchar *label,
				     const gchar *action_name,
				     GVariant *target, GMenuModel *submenu)
{
	GtkWidget *button = gtk_button_new();
	GtkWidget *content = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	GtkWidget *label_widget = gtk_label_new(label);
	GtkEventController *motion;
	UtilFlyoutRow *row;

	gtk_label_set_xalign(GTK_LABEL(label_widget), 0.0);
	gtk_widget_set_hexpand(label_widget, TRUE);
	gtk_box_append(GTK_BOX(content), label_widget);
	if (submenu)
	{
		GtkWidget *arrow =
			gtk_image_new_from_icon_name("go-next-symbolic");

		gtk_box_append(GTK_BOX(content), arrow);
	}
	gtk_button_set_child(GTK_BUTTON(button), content);
	gtk_widget_add_css_class(button, "flat");
	gtk_widget_set_hexpand(button, TRUE);

	row = g_new0(UtilFlyoutRow, 1);
	row->level = level;
	row->action_name = action_name ? g_strdup(action_name) : NULL;
	row->target = target ? g_variant_ref(target) : NULL;
	row->submenu = submenu ? g_object_ref(submenu) : NULL;
	g_object_set_data_full(G_OBJECT(button), "xmms-flyout-row", row,
			       util_flyout_row_free);
	if (action_name && level->actions)
	{
		const gchar *name = util_flyout_action_name(level->actions,
							    action_name);

		if (g_action_group_has_action(level->actions, name))
			gtk_widget_set_sensitive(button,
				g_action_group_get_action_enabled(
					level->actions, name));
	}
	g_signal_connect(button, "clicked",
			 G_CALLBACK(util_flyout_row_clicked), row);
	motion = gtk_event_controller_motion_new();
	g_signal_connect(motion, "enter", G_CALLBACK(util_flyout_row_enter),
			 NULL);
	g_signal_connect(motion, "leave", G_CALLBACK(util_flyout_row_leave),
			 NULL);
	gtk_widget_add_controller(button, motion);
	return button;
}

static void util_flyout_build_model(UtilFlyoutLevel *level, GMenuModel *model)
{
	gint i, n = g_menu_model_get_n_items(model);

	for (i = 0; i < n; i++)
	{
		GMenuModel *section, *submenu;
		GVariant *label_v, *action_v, *target;
		gchar *label, *action;
		GtkWidget *button;

		section = g_menu_model_get_item_link(model, i,
						     G_MENU_LINK_SECTION);
		if (section)
		{
			if (level->has_rows)
				level->separator_pending = TRUE;
			util_flyout_build_model(level, section);
			level->separator_pending = TRUE;
			g_object_unref(section);
			continue;
		}
		label_v = g_menu_model_get_item_attribute_value(model, i,
			G_MENU_ATTRIBUTE_LABEL, G_VARIANT_TYPE_STRING);
		if (!label_v)
			continue;
		label = g_variant_dup_string(label_v, NULL);
		g_variant_unref(label_v);
		submenu = g_menu_model_get_item_link(model, i,
						     G_MENU_LINK_SUBMENU);
		action_v = g_menu_model_get_item_attribute_value(model, i,
			G_MENU_ATTRIBUTE_ACTION, G_VARIANT_TYPE_STRING);
		action = action_v ? g_variant_dup_string(action_v, NULL) : NULL;
		if (action_v)
			g_variant_unref(action_v);
		target = g_menu_model_get_item_attribute_value(model, i,
			G_MENU_ATTRIBUTE_TARGET, NULL);
		button = util_flyout_button(level, label, action, target,
					    submenu);
		util_flyout_add_row(level, button);
		g_free(label);
		g_free(action);
		if (target)
			g_variant_unref(target);
		if (submenu)
			g_object_unref(submenu);
	}
}

static UtilFlyoutLevel *util_flyout_level_new(GMenuModel *model,
					      GActionGroup *actions,
					      UtilFlyoutLevel *root,
					      UtilFlyoutLevel *parent)
{
	UtilFlyoutLevel *level = g_new0(UtilFlyoutLevel, 1);

	level->popover = gtk_popover_new();
	gtk_popover_set_has_arrow(GTK_POPOVER(level->popover), FALSE);
	level->box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_popover_set_child(GTK_POPOVER(level->popover), level->box);
	level->actions = actions;
	level->root = root ? root : level;
	g_object_set_data_full(G_OBJECT(level->popover), "xmms-flyout-level",
			       level, util_flyout_level_free);
	if (!parent)
		g_signal_connect(level->popover, "hide",
				 G_CALLBACK(util_flyout_root_hide), level);
	util_flyout_build_model(level, model);
	return level;
}

static void util_flyout_open_child(UtilFlyoutLevel *level, GtkWidget *button,
				   GMenuModel *model)
{
	UtilFlyoutLevel *child;

	if (level->child && level->child->trigger_button == button)
	{
		gtk_popover_popup(GTK_POPOVER(level->child->popover));
		return;
	}
	util_flyout_close_child(level);
	child = util_flyout_level_new(model, level->actions, level->root,
				      level);
	child->trigger_button = button;
	gtk_widget_set_parent(child->popover, button);
	gtk_popover_set_position(GTK_POPOVER(child->popover), GTK_POS_RIGHT);
	level->child = child;
	gtk_popover_popup(GTK_POPOVER(child->popover));
}

void util_menu_popup_flyout(GtkWidget **slot, GMenuModel *model,
			    GtkWidget *parent, GActionGroup *actions,
			    guint x_root, guint y_root)
{
	UtilFlyoutLevel *root;

	if (!slot || !model || !parent)
		return;
	if (*slot)
	{
		root = g_object_get_data(G_OBJECT(*slot), "xmms-flyout-level");
		if (root)
			util_flyout_dismiss(root);
		gtk_widget_unparent(*slot);
		*slot = NULL;
	}
	root = util_flyout_level_new(model, actions, NULL, NULL);
	*slot = root->popover;
	gtk_widget_set_parent(root->popover, parent);
	util_menu_present(parent, root->popover, x_root, y_root);
}

