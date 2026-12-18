/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "flyout_menu.h"
#include "util_menu.h"

void util_flyout_cancel_hover(UtilFlyoutLevel *level)
{
	if (level->hover_tag)
		g_source_remove(level->hover_tag);
	level->hover_tag = 0;
	level->hover_button = NULL;
}

static gboolean util_flyout_level_has_focus(UtilFlyoutLevel *level,
					    GtkWidget *focus)
{
	if (!focus)
		return FALSE;
	if (focus == level->popover ||
	    gtk_widget_is_ancestor(focus, level->popover))
		return TRUE;
	return level->child && util_flyout_level_has_focus(level->child, focus);
}

void util_flyout_close_child(UtilFlyoutLevel *level)
{
	UtilFlyoutLevel *child = level->child;
	GtkWidget *trigger;
	GtkWidget *focus = NULL;
	GtkRoot *root;
	gboolean restore_focus;

	if (!child)
		return;
	level->child = NULL;
	trigger = child->trigger_button;
	root = gtk_widget_get_root(child->popover);
	if (root)
		focus = gtk_root_get_focus(root);
	restore_focus = util_flyout_level_has_focus(child, focus);
	util_flyout_cancel_hover(child);
	util_flyout_close_child(child);
	if (trigger)
		util_flyout_item_set_expanded(trigger, FALSE);
	gtk_popover_popdown(GTK_POPOVER(child->popover));
	gtk_widget_unparent(child->popover);
	if (restore_focus && trigger && gtk_widget_get_mapped(trigger))
		gtk_widget_grab_focus(trigger);
}

void util_flyout_dismiss(UtilFlyoutLevel *root)
{
	util_flyout_cancel_hover(root);
	util_flyout_close_child(root);
	gtk_popover_popdown(GTK_POPOVER(root->popover));
}

static void util_flyout_level_free(gpointer data)
{
	UtilFlyoutLevel *level = data;

	util_flyout_cancel_hover(level);
	g_clear_object(&level->actions);
	if (level->items)
		g_ptr_array_unref(level->items);
	g_free(level);
}

static void util_flyout_root_hide(GtkWidget *widget, gpointer data)
{
	UtilFlyoutLevel *root = data;

	(void) widget;
	util_flyout_cancel_hover(root);
	util_flyout_close_child(root);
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
	if (!button || !gtk_widget_get_visible(level->popover) ||
	    !gtk_widget_get_mapped(level->popover))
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
	else if (level->child)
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

void util_flyout_activate_row(UtilFlyoutRow *row, GtkWidget *button)
{
	UtilFlyoutLevel *level = row->level;

	if (button && !gtk_widget_get_sensitive(button))
		return;
	if (row->submenu)
	{
		util_flyout_cancel_hover(level);
		util_flyout_open_child(level, button, row->submenu);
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

static void util_flyout_row_clicked(GtkButton *button, gpointer data)
{
	UtilFlyoutRow *row = data;

	util_flyout_activate_row(row, GTK_WIDGET(button));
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
	g_ptr_array_add(level->items, row);
}

static void util_flyout_add_accel(GtkWidget *content, const gchar *accel)
{
	guint key;
	GdkModifierType mods;
	gchar *text;
	GtkWidget *label;

	if (!accel || !gtk_accelerator_parse(accel, &key, &mods))
		return;
	text = gtk_accelerator_get_label(key, mods);
	label = gtk_label_new(text);
	gtk_widget_add_css_class(label, "dim-label");
	gtk_box_append(GTK_BOX(content), label);
	g_free(text);
}

static GtkWidget *util_flyout_button(UtilFlyoutLevel *level,
				     const gchar *label,
				     const gchar *action_name,
				     GVariant *target, GMenuModel *submenu,
				     const gchar *accel)
{
	const gchar *name = util_flyout_action_name(level->actions, action_name);
	GVariant *state = NULL;
	GtkAccessibleRole role = GTK_ACCESSIBLE_ROLE_MENU_ITEM;
	gboolean enabled = TRUE;
	GtkWidget *button;
	GtkWidget *content = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	GtkWidget *label_widget = gtk_label_new(label);
	GtkEventController *motion;
	UtilFlyoutRow *row;

	if (name && level->actions)
		g_action_group_query_action(level->actions, name, &enabled,
					    NULL, NULL, NULL, &state);
	if (state)
		role = target ? GTK_ACCESSIBLE_ROLE_MENU_ITEM_RADIO :
				GTK_ACCESSIBLE_ROLE_MENU_ITEM_CHECKBOX;
	button = util_flyout_menu_item_new(role);
	gtk_label_set_xalign(GTK_LABEL(label_widget), 0.0);
	gtk_widget_set_hexpand(label_widget, TRUE);
	gtk_box_append(GTK_BOX(content), label_widget);
	util_flyout_add_accel(content, accel);
	if (submenu)
		gtk_box_append(GTK_BOX(content),
			       gtk_image_new_from_icon_name("go-next-symbolic"));
	gtk_button_set_child(GTK_BUTTON(button), content);
	gtk_widget_add_css_class(button, "flat");
	gtk_widget_set_hexpand(button, TRUE);
	util_flyout_item_set_label(button, label);
	if (submenu)
	{
		util_flyout_item_set_submenu(button, TRUE);
		util_flyout_item_set_expanded(button, FALSE);
	}
	row = g_new0(UtilFlyoutRow, 1);
	row->level = level;
	row->action_name = action_name ? g_strdup(action_name) : NULL;
	row->target = target ? g_variant_ref(target) : NULL;
	row->submenu = submenu ? g_object_ref(submenu) : NULL;
	g_object_set_data_full(G_OBJECT(button), "xmms-flyout-row", row,
			       util_flyout_row_free);
	if (state)
	{
		level->has_indicators = TRUE;
		row->indicator = gtk_label_new(NULL);
		gtk_widget_set_size_request(row->indicator, 16, -1);
		gtk_box_prepend(GTK_BOX(content), row->indicator);
		util_flyout_update_state(button, row, state);
		g_variant_unref(state);
	}
	gtk_widget_set_sensitive(button, enabled);
	util_flyout_item_set_enabled(button, enabled);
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
		gchar *label, *action, *accel = NULL;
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
		g_menu_model_get_item_attribute(model, i, "accel", "s", &accel);
		button = util_flyout_button(level, label, action, target,
					    submenu, accel);
		g_free(accel);
		util_flyout_add_row(level, button);
		g_free(label);
		g_free(action);
		if (target)
			g_variant_unref(target);
		if (submenu)
			g_object_unref(submenu);
	}
}

static void util_flyout_place_child(UtilFlyoutLevel *child, GtkWidget *button)
{
	gint minimum, height, trigger_height;

	gtk_widget_measure(child->box, GTK_ORIENTATION_VERTICAL, -1,
			   &minimum, &height, NULL, NULL);
	trigger_height = gtk_widget_get_height(button);
	gtk_popover_set_position(GTK_POPOVER(child->popover), GTK_POS_RIGHT);
	gtk_popover_set_offset(GTK_POPOVER(child->popover),
			       -UTIL_MENU_FLYOUT_ATTACH_OFFSET,
			       (height - trigger_height) / 2);
}

static UtilFlyoutLevel *util_flyout_level_new(GMenuModel *model,
					      GActionGroup *actions,
					      UtilFlyoutLevel *root,
					      UtilFlyoutLevel *parent)
{
	UtilFlyoutLevel *level = g_new0(UtilFlyoutLevel, 1);
	GtkWidget *menu;

	level->popover = gtk_popover_new();
	gtk_popover_set_has_arrow(GTK_POPOVER(level->popover), FALSE);
	menu = util_flyout_menu_new(&level->box);
	gtk_popover_set_child(GTK_POPOVER(level->popover), menu);
	level->actions = actions ? g_object_ref(actions) : NULL;
	level->root = root ? root : level;
	util_menu_install_dismissal(level->popover, level->root->popover);
	level->parent = parent;
	level->items = g_ptr_array_new();
	g_object_set_data_full(G_OBJECT(level->popover), "xmms-flyout-level",
			       level, util_flyout_level_free);
	util_flyout_watch_actions(level);
	if (!parent)
		g_signal_connect(level->popover, "hide",
				 G_CALLBACK(util_flyout_root_hide), level);
	util_flyout_build_model(level, model);
	if (level->has_indicators)
	{
		for (guint i = 0; i < level->items->len; i++)
		{
			GtkWidget *item = g_ptr_array_index(level->items, i);
			UtilFlyoutRow *row = g_object_get_data(G_OBJECT(item),
							       "xmms-flyout-row");
			GtkWidget *content = gtk_button_get_child(GTK_BUTTON(item));

			if (!row->indicator)
				gtk_widget_set_margin_start(content, 16 +
					gtk_box_get_spacing(GTK_BOX(content)));
		}
	}
	util_flyout_install_navigation(level);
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
	util_flyout_place_child(child, button);
	level->child = child;
	util_flyout_item_set_expanded(button, TRUE);
	gtk_popover_popup(GTK_POPOVER(child->popover));
}

GtkWidget *util_menu_flyout_new(GMenuModel *model, GActionGroup *actions)
{
	return util_flyout_level_new(model, actions, NULL, NULL)->popover;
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
	*slot = util_menu_flyout_new(model, actions);
	gtk_widget_set_parent(*slot, parent);
	util_menu_present(parent, *slot, x_root, y_root);
}
