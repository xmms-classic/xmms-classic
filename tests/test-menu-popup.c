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

static void assert_fully_visible(GtkWidget * popover, const gchar * what)
{
	GtkWidget *scroller = gtk_popover_get_child(GTK_POPOVER(popover));
	GtkAdjustment *adjustment;

	g_assert_nonnull(scroller);
	g_assert_true(GTK_IS_SCROLLED_WINDOW(scroller));
	adjustment = gtk_scrolled_window_get_vadjustment(
		GTK_SCROLLED_WINDOW(scroller));
	g_test_message("%s: height %d, content %.1f, page %.1f", what,
		       gtk_widget_get_height(popover),
		       gtk_adjustment_get_upper(adjustment),
		       gtk_adjustment_get_page_size(adjustment));
	g_assert_cmpfloat(gtk_adjustment_get_upper(adjustment), <=,
			  gtk_adjustment_get_page_size(adjustment) + 0.5);
}

static void test_multi_section_menu_fits(void)
{
	GtkWidget *popover;
	GMenu *menu, *section, *branch;
	gint i;

	menu = g_menu_new();
	for (i = 0; i < 3; i++)
		g_menu_append(menu, _("Test item"), "mw.test");
	section = g_menu_new();
	for (i = 0; i < 5; i++)
	{
		gchar *label = g_strdup_printf("Submenu %d", i + 1);

		branch = g_menu_new();
		g_menu_append(branch, _("Sub item"), "mw.test");
		g_menu_append(branch, _("Sub item"), "mw.test");
		g_menu_append_submenu(section, label, G_MENU_MODEL(branch));
		g_free(label);
	}
	g_menu_append_section(menu, NULL, G_MENU_MODEL(section));

	util_menu_popup(menu, 100, 100);
	pump();

	popover = find_popover(test_window);
	g_assert_nonnull(popover);
	g_assert_true(gtk_widget_get_mapped(popover));
	assert_fully_visible(popover, "multi-section menu");

	gtk_popover_popdown(GTK_POPOVER(popover));
	g_object_unref(menu);
}

static gint activated = 0;

static void on_test_action(GSimpleAction * action, GVariant * parameter,
			   gpointer data)
{
	activated++;
}

static GtkWidget *find_button_with_label(GtkWidget * widget,
					 const gchar * text)
{
	GtkWidget *child, *parent, *found;

	if (GTK_IS_LABEL(widget) &&
	    g_strcmp0(gtk_label_get_text(GTK_LABEL(widget)), text) == 0)
	{
		parent = gtk_widget_get_parent(widget);
		while (parent && !GTK_IS_BUTTON(parent))
			parent = gtk_widget_get_parent(parent);
		if (parent)
			return parent;
	}
	for (child = gtk_widget_get_first_child(widget); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		found = find_button_with_label(child, text);
		if (found)
			return found;
	}
	return NULL;
}

static GtkWidget *find_popover_with_label(GtkWidget * widget,
					  const gchar * label)
{
	GtkWidget *child, *found;

	for (child = gtk_widget_get_first_child(widget); child;
	     child = gtk_widget_get_next_sibling(child))
	{
		found = find_popover_with_label(child, label);
		if (found)
			return found;
	}
	if (GTK_IS_POPOVER(widget) && gtk_widget_get_mapped(widget) &&
	    find_button_with_label(widget, label))
		return widget;
	return NULL;
}

static GtkEventController *find_motion_controller(GtkWidget * widget)
{
	GListModel *controllers = gtk_widget_observe_controllers(widget);
	GtkEventController *motion = NULL;
	guint i, n = g_list_model_get_n_items(controllers);

	for (i = 0; i < n; i++)
	{
		GObject *controller = g_list_model_get_item(controllers, i);

		if (GTK_IS_EVENT_CONTROLLER_MOTION(controller))
			motion = GTK_EVENT_CONTROLLER(controller);
		g_object_unref(controller);
		if (motion)
			break;
	}
	g_object_unref(controllers);
	return motion;
}

static void test_submenu_keeps_trigger_visible(void)
{
	GMenu *menu = g_menu_new(), *branch = g_menu_new();
	GtkWidget *root, *trigger, *item;
	GtkEventController *motion;
	gint i;

	for (i = 0; i < 8; i++)
		g_menu_append(menu, "Main item", "mw.test");
	g_menu_append(branch, "Preferences", "mw.test");
	g_menu_append_submenu(menu, "Options", G_MENU_MODEL(branch));
	util_menu_popup(menu, 100, 100);
	pump();
	root = find_popover(test_window);
	trigger = find_labeled_item(root, "Options");
	g_assert_nonnull(trigger);
	motion = find_motion_controller(root);
	g_assert_nonnull(motion);
	g_signal_emit_by_name(motion, "enter", 10.0, 10.0);
	g_signal_emit_by_name(trigger, "clicked");
	g_signal_emit_by_name(motion, "leave");
	for (i = 0; i < 5; i++)
		pump();

	item = find_labeled_item(root, "Preferences");
	g_assert_nonnull(item);
	g_assert_true(gtk_widget_get_mapped(item));
	g_assert_true(gtk_widget_get_mapped(trigger));
	g_assert_true(gtk_widget_get_native(item) != GTK_NATIVE(root));
	gtk_popover_popdown(GTK_POPOVER(root));
	pump();
	g_object_unref(branch);
	g_object_unref(menu);
}

static void test_hover_opens_flyout_submenu(void)
{
	GtkWidget *root = NULL, *trigger, *child, *button;
	GSimpleActionGroup *group;
	GSimpleAction *action;
	GtkEventController *motion;
	GMenu *menu, *branch;

	activated = 0;
	group = g_simple_action_group_new();
	action = g_simple_action_new("test", NULL);
	g_signal_connect(action, "activate", G_CALLBACK(on_test_action), NULL);
	g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(action));
	g_object_unref(action);

	menu = g_menu_new();
	g_menu_append(menu, _("Main item"), "mw.test");
	branch = g_menu_new();
	g_menu_append(branch, _("Sub item"), "mw.test");
	g_menu_append_submenu(menu, "Submenu 1", G_MENU_MODEL(branch));

	util_menu_popup_flyout(&root, G_MENU_MODEL(menu), test_window,
			       G_ACTION_GROUP(group), 100, 100);
	pump();
	g_assert_nonnull(root);
	g_assert_true(GTK_IS_POPOVER(root));
	g_assert_true(gtk_widget_get_mapped(root));
	g_assert_null(find_popover_with_label(test_window, "Sub item"));

	trigger = find_button_with_label(root, "Submenu 1");
	g_assert_nonnull(trigger);
	motion = find_motion_controller(trigger);
	g_assert_nonnull(motion);

	g_signal_emit_by_name(motion, "enter", 0.0, 0.0);
	g_usleep(350 * 1000);
	pump();

	child = find_popover_with_label(test_window, "Sub item");
	g_assert_nonnull(child);
	g_assert_true(gtk_widget_get_mapped(child));
	g_assert_true(gtk_widget_get_mapped(root));

	button = find_button_with_label(child, "Sub item");
	g_assert_nonnull(button);
	g_signal_emit_by_name(button, "clicked");
	g_assert_cmpint(activated, ==, 1);
	pump();
	g_assert_false(gtk_widget_get_mapped(root));

	gtk_widget_unparent(root);
	g_object_unref(menu);
	g_object_unref(group);
}

static void hover_button(GtkWidget * button)
{
	GtkEventController *motion = find_motion_controller(button);

	g_assert_nonnull(motion);
	g_signal_emit_by_name(motion, "enter", 0.0, 0.0);
	g_usleep(350 * 1000);
	pump();
}

static void test_switching_submenu_keeps_parent_flyouts(void)
{
	GtkWidget *root = NULL, *trigger, *middle, *child, *leaf;
	GSimpleActionGroup *group;
	GSimpleAction *action;
	GMenu *menu, *sort, *selection, *list;

	activated = 0;
	group = g_simple_action_group_new();
	action = g_simple_action_new("test", NULL);
	g_signal_connect(action, "activate", G_CALLBACK(on_test_action), NULL);
	g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(action));
	g_object_unref(action);

	list = g_menu_new();
	g_menu_append(list, _("By Title"), "mw.test");
	selection = g_menu_new();
	g_menu_append(selection, _("Select All"), "mw.test");
	sort = g_menu_new();
	g_menu_append_submenu(sort, "Sort List", G_MENU_MODEL(list));
	g_menu_append_submenu(sort, "Selection", G_MENU_MODEL(selection));
	g_menu_append(sort, _("Randomize List"), "mw.test");
	menu = g_menu_new();
	g_menu_append(menu, _("Main item"), "mw.test");
	g_menu_append_submenu(menu, "Sort", G_MENU_MODEL(sort));

	util_menu_popup_flyout(&root, G_MENU_MODEL(menu), test_window,
			       G_ACTION_GROUP(group), 100, 100);
	pump();
	g_assert_nonnull(root);

	trigger = find_button_with_label(root, "Sort");
	g_assert_nonnull(trigger);
	hover_button(trigger);
	middle = find_popover_with_label(test_window, "Selection");
	g_assert_nonnull(middle);
	g_assert_true(gtk_widget_get_mapped(middle));

	trigger = find_button_with_label(middle, "Selection");
	g_assert_nonnull(trigger);
	hover_button(trigger);
	child = find_popover_with_label(test_window, "Select All");
	g_assert_nonnull(child);
	g_assert_true(gtk_widget_get_mapped(child));

	trigger = find_button_with_label(middle, "Sort List");
	g_assert_nonnull(trigger);
	hover_button(trigger);
	g_assert_true(gtk_widget_get_mapped(root));
	g_assert_true(gtk_widget_get_mapped(middle));
	child = find_popover_with_label(test_window, "By Title");
	g_assert_nonnull(child);
	g_assert_true(gtk_widget_get_mapped(child));

	leaf = find_button_with_label(child, "By Title");
	g_assert_nonnull(leaf);
	g_signal_emit_by_name(leaf, "clicked");
	g_assert_cmpint(activated, ==, 1);
	pump();
	g_assert_false(gtk_widget_get_mapped(root));

	gtk_widget_unparent(root);
	g_object_unref(menu);
	g_object_unref(group);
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
	g_setenv("GSK_RENDERER", "cairo", TRUE);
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
	g_test_add_func("/menu-popup/multi-section-menu-fits",
			test_multi_section_menu_fits);
	g_test_add_func("/menu-popup/submenu-keeps-trigger-visible",
			test_submenu_keeps_trigger_visible);
	g_test_add_func("/menu-popup/hover-opens-flyout-submenu",
			test_hover_opens_flyout_submenu);
	g_test_add_func("/menu-popup/switching-submenu-keeps-parent-flyouts",
			test_switching_submenu_keeps_parent_flyouts);
	g_test_add_func("/menu-popup/item-activates-action",
			test_item_activates_its_action);

	return g_test_run();
}
