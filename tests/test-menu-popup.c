#include <gtk/gtk.h>
#include <gdk/x11/gdkx.h>
#include <X11/Xlib.h>

#include "test-frame-timings-filter.h"

#include "../xmms/widget.h"
#include "../xmms/util.h"

static GtkWidget *test_window = NULL;
static gint screen_width, screen_height;

static void pump(void)
{
	gint i;

	for (i = 0; i < 50; i++)
	{
		g_usleep(2000);
		while (g_main_context_iteration(NULL, FALSE))
			;
	}
}

static GtkWidget *find_popover(GtkWidget * window)
{
	GtkWidget *child;

	for (child = gtk_widget_get_first_child(window); child;
	     child = gtk_widget_get_next_sibling(child))
		if (GTK_IS_POPOVER(child))
			return child;
	return NULL;
}

static GtkWidget *find_labeled_item(GtkWidget * widget, const gchar * label)
{
	GtkWidget *child, *found;

	if (GTK_IS_LABEL(widget))
	{
		const gchar *text = gtk_label_get_text(GTK_LABEL(widget));

		if (text && !strcmp(text, label))
			return gtk_widget_get_parent(widget);
	}
	for (child = gtk_widget_get_first_child(widget); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		found = find_labeled_item(child, label);
		if (found)
			return found;
	}
	return NULL;
}

static void assert_on_screen(GtkWidget * popover, const gchar * what)
{
	GtkAllocation allocation;

	gtk_widget_get_allocation(popover, &allocation);
	g_test_message("%s: %d,%d %dx%d (screen %dx%d)", what,
		       allocation.x, allocation.y, allocation.width,
		       allocation.height, screen_width, screen_height);
	g_assert_cmpint(allocation.x, >=, -8);
	g_assert_cmpint(allocation.y, >=, -8);
	g_assert_cmpint(allocation.x + allocation.width, <=, screen_width + 8);
	g_assert_cmpint(allocation.y + allocation.height, <=, screen_height + 8);
}

static void test_popup_at_requested_point(void)
{
	GtkWidget *popover;
	GMenu *menu;
	GdkRectangle pointing;
	gint wx, wy;

	menu = g_menu_new();
	g_menu_append(menu, _("Test item"), "mw.test");

	widget_surface_root_origin(test_window, &wx, &wy);
	util_menu_popup(menu, wx + 60, wy + 40);
	pump();

	popover = find_popover(test_window);
	g_assert_nonnull(popover);
	g_assert_true(gtk_widget_get_mapped(popover));

	gtk_popover_get_pointing_to(GTK_POPOVER(popover), &pointing);
	g_assert_cmpint(pointing.x, ==, 60);
	g_assert_cmpint(pointing.y, ==, 40);
	assert_on_screen(popover, "at requested point");

	gtk_popover_popdown(GTK_POPOVER(popover));
	g_object_unref(menu);
}

static void test_popup_stays_on_screen(void)
{
	GtkWidget *popover;
	GMenu *menu;

	menu = g_menu_new();
	g_menu_append(menu, _("Test item"), "mw.test");

	util_menu_popup(menu, screen_width - 2, screen_height - 2);
	pump();

	popover = find_popover(test_window);
	g_assert_nonnull(popover);
	g_assert_true(gtk_widget_get_mapped(popover));
	assert_on_screen(popover, "at the screen corner");

	gtk_popover_popdown(GTK_POPOVER(popover));
	g_object_unref(menu);
}

static gint activated = 0;

static void on_test_action(GSimpleAction * action, GVariant * parameter,
			   gpointer data)
{
	activated++;
}

static void test_item_activates_its_action(void)
{
	GtkWidget *popover, *item;
	GSimpleActionGroup *group;
	GSimpleAction *action;
	GMenu *menu;

	activated = 0;
	group = g_simple_action_group_new();
	action = g_simple_action_new("test", NULL);
	g_signal_connect(action, "activate", G_CALLBACK(on_test_action), NULL);
	g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(action));
	g_object_unref(action);

	menu = g_menu_new();
	g_menu_append(menu, _("Test item"), "mw.test");
	util_menu_set_action_group("mw", G_ACTION_GROUP(group));
	util_menu_popup(menu, 100, 100);
	pump();

	popover = find_popover(test_window);
	g_assert_nonnull(popover);
	item = find_labeled_item(popover, "Test item");
	g_assert_nonnull(item);
	g_assert_true(item != popover);

	g_signal_emit_by_name(item, "clicked");
	g_assert_cmpint(activated, ==, 1);

	gtk_popover_popdown(GTK_POPOVER(popover));
	g_object_unref(menu);
	g_object_unref(group);
	util_menu_set_action_group(NULL, NULL);
}

int main(int argc, char **argv)
{
	GdkDisplay *display;
	GdkMonitor *monitor;
	GdkRectangle geometry;

	g_setenv("GDK_BACKEND", "x11", TRUE);
	gtk_init();
	g_test_init(&argc, &argv, NULL);
	test_ignore_frame_timings_warning();

	display = gdk_display_get_default();
	monitor = g_list_model_get_item(gdk_display_get_monitors(display), 0);
	gdk_monitor_get_geometry(monitor, &geometry);
	screen_width = geometry.width;
	screen_height = geometry.height;
	g_object_unref(monitor);

	test_window = gtk_window_new();
	gtk_window_set_default_size(GTK_WINDOW(test_window), 275, 116);
	gtk_widget_show(test_window);
	while (!gtk_widget_get_mapped(test_window))
		g_main_context_iteration(NULL, TRUE);

	g_test_add_func("/menu-popup/at-requested-point",
			test_popup_at_requested_point);
	g_test_add_func("/menu-popup/stays-on-screen", test_popup_stays_on_screen);
	g_test_add_func("/menu-popup/item-activates-action",
			test_item_activates_its_action);

	return g_test_run();
}
