/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "menu-test-support.h"

void menu_test_pump(void)
{
	gint i;

	for (i = 0; i < 50; i++)
	{
		g_usleep(2000);
		while (g_main_context_iteration(NULL, FALSE))
			;
	}
}

GtkWidget *menu_test_find_button(GtkWidget * widget, const gchar * text)
{
	GtkWidget *child, *parent, *found;

	if (GTK_IS_LABEL(widget) &&
	    g_strcmp0(gtk_label_get_text(GTK_LABEL(widget)), text) == 0)
	{
		parent = gtk_widget_get_parent(widget);
		while (parent && !GTK_IS_BUTTON(parent))
			parent = gtk_widget_get_parent(parent);
		return parent;
	}
	for (child = gtk_widget_get_first_child(widget); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		found = menu_test_find_button(child, text);
		if (found)
			return found;
	}
	return NULL;
}

gboolean menu_test_widget_has_label(GtkWidget * widget, const gchar * text)
{
	GtkWidget *child;

	if (GTK_IS_LABEL(widget) &&
	    g_strcmp0(gtk_label_get_text(GTK_LABEL(widget)), text) == 0)
		return TRUE;
	for (child = gtk_widget_get_first_child(widget); child;
	     child = gtk_widget_get_next_sibling(child))
		if (menu_test_widget_has_label(child, text))
			return TRUE;
	return FALSE;
}

GtkWidget *menu_test_find_popover_with_label(GtkWidget * widget,
					     const gchar * label)
{
	GtkWidget *child, *found;

	for (child = gtk_widget_get_first_child(widget); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		found = menu_test_find_popover_with_label(child, label);
		if (found)
			return found;
	}
	if (GTK_IS_POPOVER(widget) && gtk_widget_get_mapped(widget) &&
	    menu_test_widget_has_label(widget, label))
		return widget;
	return NULL;
}

GtkEventController *menu_test_find_controller(GtkWidget * widget,
					      GType type)
{
	GListModel *controllers = gtk_widget_observe_controllers(widget);
	GtkEventController *match = NULL;
	guint i, n = g_list_model_get_n_items(controllers);

	for (i = 0; i < n; i++)
	{
		GObject *controller = g_list_model_get_item(controllers, i);

		if (G_TYPE_CHECK_INSTANCE_TYPE(controller, type) &&
		    gtk_event_controller_get_widget(
			    GTK_EVENT_CONTROLLER(controller)) == widget)
			match = GTK_EVENT_CONTROLLER(controller);
		g_object_unref(controller);
		if (match)
			break;
	}
	g_object_unref(controllers);
	return match;
}

void menu_test_hover_button(GtkWidget * button)
{
	GtkEventController *motion = menu_test_find_controller(
		button, GTK_TYPE_EVENT_CONTROLLER_MOTION);

	g_assert_nonnull(motion);
	g_signal_emit_by_name(motion, "enter", 0.0, 0.0);
	g_usleep(350 * 1000);
	menu_test_pump();
}
