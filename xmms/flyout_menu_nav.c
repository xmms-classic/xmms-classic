/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <string.h>

#include "flyout_menu.h"

#include <gdk/gdkkeysyms.h>

typedef struct
{
	GtkWidget parent_instance;
	GtkWidget *child;
} UtilFlyoutMenu;

typedef struct
{
	GtkWidgetClass parent_class;
} UtilFlyoutMenuClass;

typedef struct
{
	GtkButton parent_instance;
} UtilFlyoutMenuItem;

typedef struct
{
	GtkButtonClass parent_class;
} UtilFlyoutMenuItemClass;

G_DEFINE_TYPE(UtilFlyoutMenu, util_flyout_menu, GTK_TYPE_WIDGET)
G_DEFINE_TYPE(UtilFlyoutMenuItem, util_flyout_menu_item, GTK_TYPE_BUTTON)

static void util_flyout_menu_dispose(GObject *object)
{
	UtilFlyoutMenu *self = (UtilFlyoutMenu *) object;

	if (self->child)
	{
		GtkWidget *child = self->child;

		self->child = NULL;
		gtk_widget_unparent(child);
	}
	G_OBJECT_CLASS(util_flyout_menu_parent_class)->dispose(object);
}

static void util_flyout_menu_measure(GtkWidget *widget,
				     GtkOrientation orientation, int for_size,
				     int *minimum, int *natural,
				     int *minimum_baseline,
				     int *natural_baseline)
{
	UtilFlyoutMenu *self = (UtilFlyoutMenu *) widget;

	if (self->child)
	{
		gtk_widget_measure(self->child, orientation, for_size,
				   minimum, natural, minimum_baseline,
				   natural_baseline);
		return;
	}
	*minimum = 0;
	*natural = 0;
	if (minimum_baseline)
		*minimum_baseline = -1;
	if (natural_baseline)
		*natural_baseline = -1;
}

static void util_flyout_menu_size_allocate(GtkWidget *widget, int width,
					   int height, int baseline)
{
	UtilFlyoutMenu *self = (UtilFlyoutMenu *) widget;

	if (self->child)
		gtk_widget_allocate(self->child, width, height, baseline,
				    NULL);
}

static void util_flyout_menu_snapshot(GtkWidget *widget,
				      GtkSnapshot *snapshot)
{
	UtilFlyoutMenu *self = (UtilFlyoutMenu *) widget;

	if (self->child)
		gtk_widget_snapshot_child(widget, self->child, snapshot);
}

static void util_flyout_menu_class_init(UtilFlyoutMenuClass *klass)
{
	GtkWidgetClass *widget_class = GTK_WIDGET_CLASS(klass);

	G_OBJECT_CLASS(klass)->dispose = util_flyout_menu_dispose;
	widget_class->measure = util_flyout_menu_measure;
	widget_class->size_allocate = util_flyout_menu_size_allocate;
	widget_class->snapshot = util_flyout_menu_snapshot;
	gtk_widget_class_set_accessible_role(widget_class,
					     GTK_ACCESSIBLE_ROLE_MENU);
}

static void util_flyout_menu_init(UtilFlyoutMenu *self)
{
	self->child = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
	gtk_widget_set_parent(self->child, GTK_WIDGET(self));
}

static void util_flyout_menu_item_class_init(UtilFlyoutMenuItemClass *klass)
{
	gtk_widget_class_set_accessible_role(GTK_WIDGET_CLASS(klass),
					     GTK_ACCESSIBLE_ROLE_MENU_ITEM);
}

static void util_flyout_menu_item_init(UtilFlyoutMenuItem *self)
{
	(void) self;
}

GtkWidget *util_flyout_menu_new(GtkWidget **box_out)
{
	GtkWidget *menu = g_object_new(util_flyout_menu_get_type(), NULL);

	if (box_out)
		*box_out = ((UtilFlyoutMenu *) menu)->child;
	return menu;
}

GtkWidget *util_flyout_menu_item_new(void)
{
	return g_object_new(util_flyout_menu_item_get_type(), NULL);
}

void util_flyout_item_set_label(GtkWidget *item, const gchar *label)
{
	gtk_accessible_update_property(GTK_ACCESSIBLE(item),
				       GTK_ACCESSIBLE_PROPERTY_LABEL, label,
				       -1);
}

void util_flyout_item_set_submenu(GtkWidget *item, gboolean submenu)
{
	gtk_accessible_update_property(GTK_ACCESSIBLE(item),
				       GTK_ACCESSIBLE_PROPERTY_HAS_POPUP,
				       submenu, -1);
}

void util_flyout_item_set_enabled(GtkWidget *item, gboolean enabled)
{
	gtk_accessible_update_state(GTK_ACCESSIBLE(item),
				    GTK_ACCESSIBLE_STATE_DISABLED, !enabled,
				    -1);
}

void util_flyout_item_set_expanded(GtkWidget *item, gboolean expanded)
{
	gtk_accessible_update_state(GTK_ACCESSIBLE(item),
				    GTK_ACCESSIBLE_STATE_EXPANDED, expanded,
				    -1);
}

static GtkWidget *util_flyout_focused_item(UtilFlyoutLevel *level)
{
	GtkRoot *root = gtk_widget_get_root(level->box);
	GtkWidget *focus;

	if (!root || !level->items)
		return NULL;
	focus = gtk_root_get_focus(root);
	if (!focus)
		return NULL;
	for (guint i = 0; i < level->items->len; i++)
		if (g_ptr_array_index(level->items, i) == focus)
			return focus;
	return NULL;
}

static gboolean util_flyout_item_navigable(GtkWidget *item)
{
	return gtk_widget_get_visible(item) && gtk_widget_get_sensitive(item);
}

static void util_flyout_focus_from(UtilFlyoutLevel *level, gint start,
				   gint direction)
{
	gint count;

	if (!level->items || level->items->len == 0)
		return;
	count = (gint) level->items->len;
	for (gint step = 0; step < count; step++)
	{
		gint index = ((start + direction * step) % count + count)
			% count;
		GtkWidget *item = g_ptr_array_index(level->items, index);

		if (util_flyout_item_navigable(item))
		{
			gtk_widget_grab_focus(item);
			return;
		}
	}
}

static gint util_flyout_focused_index(UtilFlyoutLevel *level)
{
	GtkWidget *focus = util_flyout_focused_item(level);

	if (!focus)
		return -1;
	for (guint i = 0; i < level->items->len; i++)
		if (g_ptr_array_index(level->items, i) == focus)
			return (gint) i;
	return -1;
}

void util_flyout_focus_first(UtilFlyoutLevel *level)
{
	if (!level || !level->items || level->items->len == 0)
		return;
	util_flyout_focus_from(level, 0, 1);
}

static void util_flyout_focus_last(UtilFlyoutLevel *level)
{
	if (!level || !level->items || level->items->len == 0)
		return;
	util_flyout_focus_from(level, (gint) level->items->len - 1, -1);
}

static void util_flyout_focus_step(UtilFlyoutLevel *level, gint direction)
{
	gint current = util_flyout_focused_index(level);
	gint start;

	if (!level->items || level->items->len == 0)
		return;
	if (current < 0)
		start = direction > 0 ? 0 : (gint) level->items->len - 1;
	else
		start = current + direction;
	util_flyout_focus_from(level, start, direction);
}

static gboolean util_flyout_key_pressed(GtkEventControllerKey *controller,
					guint keyval, guint keycode,
					GdkModifierType state, gpointer data)
{
	UtilFlyoutLevel *level = data;
	GtkWidget *focused = util_flyout_focused_item(level);
	UtilFlyoutRow *row = focused ?
		g_object_get_data(G_OBJECT(focused), "xmms-flyout-row") : NULL;

	(void) controller;
	(void) keycode;
	switch (keyval)
	{
		case GDK_KEY_Up:
		case GDK_KEY_KP_Up:
			util_flyout_focus_step(level, -1);
			return TRUE;
		case GDK_KEY_Down:
		case GDK_KEY_KP_Down:
			util_flyout_focus_step(level, 1);
			return TRUE;
		case GDK_KEY_Tab:
			util_flyout_focus_step(level,
				(state & GDK_SHIFT_MASK) ? -1 : 1);
			return TRUE;
		case GDK_KEY_ISO_Left_Tab:
			util_flyout_focus_step(level, -1);
			return TRUE;
		case GDK_KEY_Home:
		case GDK_KEY_KP_Home:
			util_flyout_focus_first(level);
			return TRUE;
		case GDK_KEY_End:
		case GDK_KEY_KP_End:
			util_flyout_focus_last(level);
			return TRUE;
		case GDK_KEY_Right:
		case GDK_KEY_KP_Right:
			if (focused && row && row->submenu)
			{
				util_flyout_activate_row(row, focused);
				if (level->child)
					util_flyout_focus_first(level->child);
			}
			return TRUE;
		case GDK_KEY_Left:
		case GDK_KEY_KP_Left:
		case GDK_KEY_Escape:
			if (level->parent)
			{
				UtilFlyoutLevel *parent = level->parent;
				GtkWidget *trigger = level->trigger_button;

				util_flyout_close_child(parent);
				if (trigger)
					gtk_widget_grab_focus(trigger);
			}
			else
				util_flyout_dismiss(level->root);
			return TRUE;
		case GDK_KEY_Return:
		case GDK_KEY_KP_Enter:
		case GDK_KEY_ISO_Enter:
		case GDK_KEY_space:
			if (!focused)
			{
				util_flyout_focus_first(level);
				return TRUE;
			}
			if (row)
			{
				util_flyout_activate_row(row, focused);
				if (row->submenu && level->child)
					util_flyout_focus_first(level->child);
			}
			return TRUE;
		default:
			return FALSE;
	}
}

static gboolean util_flyout_any_inside(UtilFlyoutLevel *level)
{
	if (level->pointer_inside)
		return TRUE;
	for (UtilFlyoutLevel *child = level->child; child;
	     child = child->child)
		if (util_flyout_any_inside(child))
			return TRUE;
	return FALSE;
}

void util_flyout_cancel_leave(UtilFlyoutLevel *level)
{
	if (!level || !level->leave_tag)
		return;
	g_source_remove(level->leave_tag);
	level->leave_tag = 0;
}

static gboolean util_flyout_leave_timeout(gpointer data)
{
	UtilFlyoutLevel *root = data;

	root->leave_tag = 0;
	if (!util_flyout_any_inside(root))
		util_flyout_dismiss(root);
	return G_SOURCE_REMOVE;
}

static void util_flyout_pointer_enter(GtkEventControllerMotion *controller,
				      gdouble x, gdouble y, gpointer data)
{
	UtilFlyoutLevel *level = data;
	gint width = gtk_widget_get_width(level->popover);
	gint height = gtk_widget_get_height(level->popover);

	(void) controller;
	if (x < 0 || y < 0 || x >= width || y >= height)
		return;
	level->pointer_inside = TRUE;
	util_flyout_cancel_leave(level->root);
}

static void util_flyout_pointer_leave(GtkEventControllerMotion *controller,
				      gpointer data)
{
	UtilFlyoutLevel *level = data;
	UtilFlyoutLevel *root = level->root;
	gboolean was_inside = level->pointer_inside;

	(void) controller;
	level->pointer_inside = FALSE;
	if (!was_inside)
		return;
	util_flyout_cancel_leave(root);
	if (!util_flyout_any_inside(root))
		root->leave_tag = g_timeout_add(UTIL_MENU_LEAVE_DELAY_MS,
						util_flyout_leave_timeout,
						root);
}

static void util_flyout_level_map(GtkWidget *widget, gpointer data)
{
	(void) widget;
	util_flyout_focus_first(data);
}

const gchar *util_flyout_action_name(GActionGroup *actions,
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

static void util_flyout_action_enabled_changed(GActionGroup *actions,
					       const gchar *action_name,
					       gboolean enabled,
					       gpointer data)
{
	UtilFlyoutLevel *level = g_object_get_data(G_OBJECT(data),
						   "xmms-flyout-level");

	if (!level || !level->items)
		return;
	for (guint i = 0; i < level->items->len; i++)
	{
		GtkWidget *button = g_ptr_array_index(level->items, i);
		UtilFlyoutRow *row = g_object_get_data(G_OBJECT(button),
						       "xmms-flyout-row");

		if (!row || !row->action_name)
			continue;
		if (g_strcmp0(util_flyout_action_name(actions,
						      row->action_name),
			      action_name) != 0)
			continue;
		gtk_widget_set_sensitive(button, enabled);
		util_flyout_item_set_enabled(button, enabled);
	}
}

void util_flyout_watch_actions(UtilFlyoutLevel *level)
{
	if (!level->actions)
		return;
	g_signal_connect_object(G_OBJECT(level->actions),
				"action-enabled-changed",
				G_CALLBACK(util_flyout_action_enabled_changed),
				level->popover, 0);
}

void util_flyout_install_navigation(UtilFlyoutLevel *level)
{
	GtkEventController *key = gtk_event_controller_key_new();
	GtkEventController *motion = gtk_event_controller_motion_new();

	gtk_event_controller_set_propagation_phase(key, GTK_PHASE_CAPTURE);
	g_signal_connect(key, "key-pressed",
			 G_CALLBACK(util_flyout_key_pressed), level);
	gtk_widget_add_controller(level->popover, key);
	g_signal_connect(motion, "enter",
			 G_CALLBACK(util_flyout_pointer_enter), level);
	g_signal_connect(motion, "leave",
			 G_CALLBACK(util_flyout_pointer_leave), level);
	gtk_widget_add_controller(level->popover, motion);
	g_signal_connect(level->popover, "map",
			 G_CALLBACK(util_flyout_level_map), level);
}
