/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "flyout_menu.h"
#include "util_menu.h"
#include "widget.h"

/*
 * GtkPopoverMenu stacks submenus inside one popover; cascading sibling
 * flyouts need this renderer, kept to the same menu semantics.
 */

void util_flyout_cancel_hover(UtilFlyoutLevel *level)
{
	if (level->hover_tag)
		g_source_remove(level->hover_tag);
	level->hover_tag = 0;
	level->hover_button = NULL;
}

static void util_flyout_cancel_timers(UtilFlyoutLevel *level)
{
	util_flyout_cancel_hover(level);
	util_flyout_cancel_leave(level);
	if (level->child)
		util_flyout_cancel_timers(level->child);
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
	util_flyout_cancel_timers(child);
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
	root->pointer_inside = FALSE;
	util_flyout_cancel_timers(root);
	util_flyout_close_child(root);
	gtk_popover_popdown(GTK_POPOVER(root->popover));
}

static void util_flyout_level_free(gpointer data)
{
	UtilFlyoutLevel *level = data;

	util_flyout_cancel_hover(level);
	util_flyout_cancel_leave(level);
	if (level->items)
		g_ptr_array_unref(level->items);
	g_free(level);
}

static void util_flyout_root_hide(GtkWidget *widget, gpointer data)
{
	UtilFlyoutLevel *root = data;

	(void) widget;
	root->pointer_inside = FALSE;
	util_flyout_cancel_timers(root);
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

static GtkWidget *util_flyout_button(UtilFlyoutLevel *level,
				     const gchar *label,
				     const gchar *action_name,
				     GVariant *target, GMenuModel *submenu)
{
	GtkWidget *button = util_flyout_menu_item_new();
	GtkWidget *content = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	GtkWidget *label_widget = gtk_label_new(label);
	GtkEventController *motion;
	UtilFlyoutRow *row;

	gtk_label_set_xalign(GTK_LABEL(label_widget), 0.0);
	gtk_widget_set_hexpand(label_widget, TRUE);
	gtk_box_append(GTK_BOX(content), label_widget);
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
	if (action_name && level->actions)
	{
		const gchar *name = util_flyout_action_name(level->actions,
							    action_name);
		gboolean enabled = TRUE;

		if (g_action_group_has_action(level->actions, name))
			enabled = g_action_group_get_action_enabled(
				level->actions, name);
		gtk_widget_set_sensitive(button, enabled);
		util_flyout_item_set_enabled(button, enabled);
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

static void util_flyout_anchor_origin(GtkWidget *anchor, gint *x, gint *y)
{
	GtkWidget *native = GTK_WIDGET(gtk_widget_get_native(anchor));
	graphene_rect_t bounds;

	widget_surface_root_origin(native, x, y);
	if (anchor != native &&
	    gtk_widget_compute_bounds(anchor, native, &bounds))
	{
		*x += (gint) (bounds.origin.x + 0.5);
		*y += (gint) (bounds.origin.y + 0.5);
	}
}

static GdkMonitor *util_flyout_monitor_for(GtkWidget *anchor)
{
	GtkNative *native = gtk_widget_get_native(anchor);
	GdkSurface *surface = native ? gtk_native_get_surface(native) : NULL;
	GdkDisplay *display = gtk_widget_get_display(anchor);

	if (surface)
		return gdk_display_get_monitor_at_surface(display, surface);
	return NULL;
}

static gboolean util_flyout_widget_screen_rect(GtkWidget *widget,
					       GdkRectangle *rect)
{
	GtkNative *native = gtk_widget_get_native(widget);
	GtkWidget *native_widget;
	graphene_rect_t bounds;
	gint nx = 0, ny = 0;

	if (!native)
		return FALSE;
	native_widget = GTK_WIDGET(native);
	widget_surface_root_origin(native_widget, &nx, &ny);
	if (!gtk_widget_compute_bounds(widget, native_widget, &bounds))
		return FALSE;
	rect->x = nx + (gint) (bounds.origin.x + 0.5);
	rect->y = ny + (gint) (bounds.origin.y + 0.5);
	rect->width = MAX(1, (gint) (bounds.size.width + 0.5));
	rect->height = MAX(1, (gint) (bounds.size.height + 0.5));
	return TRUE;
}

static void util_flyout_place_child(UtilFlyoutLevel *child, GtkWidget *button)
{
	GdkRectangle trigger = { 0, 0, 1, 1 };
	GdkRectangle screen = { 0, 0, 1, 1 };
	GdkRectangle monitor_rect;
	GdkMonitor *monitor = util_flyout_monitor_for(child->anchor);
	gint ax, ay, minimum, width, height, offset_y = 0;
	gboolean place_left = FALSE;

	util_flyout_widget_screen_rect(button, &screen);
	util_flyout_anchor_origin(child->anchor, &ax, &ay);
	trigger.x = screen.x - ax;
	trigger.y = screen.y - ay;
	trigger.width = screen.width;
	trigger.height = screen.height;
	gtk_widget_measure(child->box, GTK_ORIENTATION_HORIZONTAL, -1,
			   &minimum, &width, NULL, NULL);
	gtk_widget_measure(child->box, GTK_ORIENTATION_VERTICAL, -1,
			   &minimum, &height, NULL, NULL);
	if (monitor)
	{
		gint right_space, left_space, needed;
		gint default_top, max_top, desired_top;

		gdk_monitor_get_geometry(monitor, &monitor_rect);
		right_space = monitor_rect.x + monitor_rect.width -
			(screen.x + screen.width);
		left_space = screen.x - monitor_rect.x;
		needed = width + 2 * UTIL_MENU_FLYOUT_SHADOW_MARGIN;
		if (right_space < needed && left_space > right_space)
			place_left = TRUE;
		default_top = screen.y + screen.height / 2 - height / 2;
		max_top = MAX(monitor_rect.y,
			      monitor_rect.y + monitor_rect.height - height);
		desired_top = CLAMP(screen.y, monitor_rect.y, max_top);
		offset_y = desired_top - default_top;
	}
	gtk_popover_set_position(GTK_POPOVER(child->popover),
				 place_left ? GTK_POS_LEFT : GTK_POS_RIGHT);
	gtk_popover_set_pointing_to(GTK_POPOVER(child->popover), &trigger);
	gtk_popover_set_offset(GTK_POPOVER(child->popover),
			       place_left ? UTIL_MENU_FLYOUT_ATTACH_OFFSET :
			       -UTIL_MENU_FLYOUT_ATTACH_OFFSET, offset_y);
}

static UtilFlyoutLevel *util_flyout_level_new(GMenuModel *model,
					      GActionGroup *actions,
					      UtilFlyoutLevel *root,
					      UtilFlyoutLevel *parent,
					      GtkWidget *anchor)
{
	UtilFlyoutLevel *level = g_new0(UtilFlyoutLevel, 1);
	GtkWidget *menu;

	level->popover = gtk_popover_new();
	gtk_popover_set_has_arrow(GTK_POPOVER(level->popover), FALSE);
	if (parent)
		gtk_popover_set_autohide(GTK_POPOVER(level->popover), FALSE);
	menu = util_flyout_menu_new(&level->box);
	gtk_popover_set_child(GTK_POPOVER(level->popover), menu);
	level->actions = actions;
	level->anchor = anchor;
	level->root = root ? root : level;
	level->parent = parent;
	level->items = g_ptr_array_new();
	g_object_set_data_full(G_OBJECT(level->popover), "xmms-flyout-level",
			       level, util_flyout_level_free);
	util_flyout_watch_actions(level);
	if (!parent)
		g_signal_connect(level->popover, "hide",
				 G_CALLBACK(util_flyout_root_hide), level);
	util_flyout_build_model(level, model);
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
				      level, level->anchor);
	child->trigger_button = button;
	gtk_widget_set_parent(child->popover, child->anchor);
	util_flyout_place_child(child, button);
	level->child = child;
	util_flyout_item_set_expanded(button, TRUE);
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
	root = util_flyout_level_new(model, actions, NULL, NULL, parent);
	*slot = root->popover;
	gtk_widget_set_parent(root->popover, parent);
	util_menu_present(parent, root->popover, x_root, y_root);
}
