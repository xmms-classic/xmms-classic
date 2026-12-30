#include <gtk/gtk.h>
#include <glib/gstdio.h>
#include <gdk/gdkkeysyms.h>

#include "test-frame-timings-filter.h"
#include "menu-test-support.h"

#include "../xmms/flyout_menu.h"
#include "../xmms/util_menu.h"

static GtkWidget *test_window = NULL;
static gint activated = 0;
static gchar *last_param = NULL;

static GtkWidget *focused_widget(void)
{
	GtkRoot *root = gtk_widget_get_root(test_window);

	return root ? gtk_root_get_focus(root) : NULL;
}

static void assert_focus(GtkWidget * widget)
{
	g_assert_true(focused_widget() == widget);
}

static gboolean send_key(GtkWidget * popover, guint keyval,
			 GdkModifierType state)
{
	GtkEventController *key = menu_test_find_controller(
		popover, GTK_TYPE_EVENT_CONTROLLER_KEY);
	gboolean handled = FALSE;

	g_assert_nonnull(key);
	g_signal_emit_by_name(key, "key-pressed", keyval, 0u, state,
			      &handled);
	menu_test_pump();
	return handled;
}

static void on_action(GSimpleAction * action, GVariant * parameter,
		      gpointer data)
{
	(void) action;
	(void) data;
	activated++;
	g_free(last_param);
	last_param = parameter ? g_variant_dup_string(parameter, NULL) : NULL;
}

static GSimpleActionGroup *make_action_group(void)
{
	GSimpleActionGroup *group = g_simple_action_group_new();
	GSimpleAction *action;

	action = g_simple_action_new("test", NULL);
	g_signal_connect(action, "activate", G_CALLBACK(on_action), NULL);
	g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(action));
	g_object_unref(action);
	action = g_simple_action_new("param", G_VARIANT_TYPE_STRING);
	g_signal_connect(action, "activate", G_CALLBACK(on_action), NULL);
	g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(action));
	g_object_unref(action);
	action = g_simple_action_new("disabled", NULL);
	g_simple_action_set_enabled(action, FALSE);
	g_signal_connect(action, "activate", G_CALLBACK(on_action), NULL);
	g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(action));
	g_object_unref(action);
	return group;
}

static GMenu *make_keyboard_menu(void)
{
	GMenu *menu = g_menu_new();
	GMenu *branch = g_menu_new();
	GMenuItem *item;

	g_menu_append(menu, "First", "mw.test");
	g_menu_append(menu, "Disabled", "mw.disabled");
	item = g_menu_item_new("Leaf", "mw.param");
	g_menu_item_set_attribute_value(item, G_MENU_ATTRIBUTE_TARGET,
				       g_variant_new_string("leaf"));
	g_menu_append_item(branch, item);
	g_object_unref(item);
	g_menu_append_submenu(menu, "Submenu", G_MENU_MODEL(branch));
	g_menu_append(menu, "Last", "mw.test");
	g_object_unref(branch);
	return menu;
}

static void test_keyboard_navigation(void)
{
	GtkWidget *root = NULL, *first, *disabled, *sub, *last, *child, *leaf;
	GSimpleActionGroup *group = make_action_group();
	GMenu *menu = make_keyboard_menu();

	activated = 0;
	util_menu_popup_flyout(&root, G_MENU_MODEL(menu), test_window,
			       G_ACTION_GROUP(group), 100, 100);
	menu_test_pump();
	g_assert_nonnull(root);
	g_autofree gchar *text = NULL;

	gboolean loaded = g_file_get_contents(g_getenv("XMMS_TRACE_FILE"), &text, NULL, NULL);
	g_assert_true(loaded);
	const gchar *request = strstr(text, "input.present-request");
	g_assert_nonnull(request);
	g_assert_nonnull(strstr(request, "menu.show.end"));
	g_assert_true(gtk_widget_get_mapped(root));
	first = menu_test_find_button(root, "First");
	disabled = menu_test_find_button(root, "Disabled");
	sub = menu_test_find_button(root, "Submenu");
	last = menu_test_find_button(root, "Last");
	g_assert_nonnull(first);
	g_assert_nonnull(disabled);
	g_assert_nonnull(sub);
	g_assert_nonnull(last);
	g_assert_false(gtk_widget_get_sensitive(disabled));
	g_signal_emit_by_name(disabled, "clicked");
	g_assert_cmpint(activated, ==, 0);
	assert_focus(first);
	g_assert_true(send_key(root, GDK_KEY_Down, 0));
	assert_focus(sub);
	g_assert_true(send_key(root, GDK_KEY_Down, 0));
	assert_focus(last);
	g_assert_true(send_key(root, GDK_KEY_Up, 0));
	assert_focus(sub);
	g_assert_true(send_key(root, GDK_KEY_Tab, 0));
	assert_focus(last);
	g_assert_true(send_key(root, GDK_KEY_Tab, 0));
	assert_focus(first);
	g_assert_true(send_key(root, GDK_KEY_Tab, GDK_SHIFT_MASK));
	assert_focus(last);
	g_assert_true(send_key(root, GDK_KEY_Home, 0));
	assert_focus(first);
	g_assert_true(send_key(root, GDK_KEY_End, 0));
	assert_focus(last);
	send_key(root, GDK_KEY_Home, 0);
	send_key(root, GDK_KEY_Down, 0);
	assert_focus(sub);

	g_assert_true(send_key(root, GDK_KEY_Right, 0));
	child = menu_test_find_popover_with_label(test_window, "Leaf");
	g_assert_nonnull(child);
	leaf = menu_test_find_button(child, "Leaf");
	assert_focus(leaf);
	g_assert_true(send_key(child, GDK_KEY_Left, 0));
	g_assert_null(menu_test_find_popover_with_label(test_window, "Leaf"));
	g_assert_true(gtk_widget_get_mapped(root));
	assert_focus(sub);

	send_key(root, GDK_KEY_Right, 0);
	child = menu_test_find_popover_with_label(test_window, "Leaf");
	g_assert_nonnull(child);
	g_assert_true(send_key(child, GDK_KEY_Return, 0));
	g_assert_cmpint(activated, ==, 1);
	g_assert_cmpstr(last_param, ==, "leaf");
	g_assert_false(gtk_widget_get_mapped(root));
	gtk_widget_unparent(root);
	g_free(last_param);
	last_param = NULL;
	g_object_unref(menu);
	g_object_unref(group);
}

static void test_accessibility(void)
{
	GtkWidget *root = NULL, *box, *sub, *disabled, *child;
	GSimpleActionGroup *group = make_action_group();
	GMenu *menu = make_keyboard_menu();

	util_menu_popup_flyout(&root, G_MENU_MODEL(menu), test_window,
			       G_ACTION_GROUP(group), 100, 100);
	menu_test_pump();
	g_assert_nonnull(root);
	box = gtk_popover_get_child(GTK_POPOVER(root));
	g_assert_true(gtk_accessible_get_accessible_role(
		GTK_ACCESSIBLE(box)) == GTK_ACCESSIBLE_ROLE_MENU);
	disabled = menu_test_find_button(root, "Disabled");
	sub = menu_test_find_button(root, "Submenu");
	g_assert_true(gtk_accessible_get_accessible_role(
		GTK_ACCESSIBLE(disabled)) == GTK_ACCESSIBLE_ROLE_MENU_ITEM);
	g_assert_true(gtk_test_accessible_has_state(
		GTK_ACCESSIBLE(disabled), GTK_ACCESSIBLE_STATE_DISABLED));
	g_assert_false(gtk_widget_get_sensitive(disabled));
	{
		GAction *action = g_action_map_lookup_action(
			G_ACTION_MAP(group), "disabled");

		g_assert_nonnull(action);
		g_simple_action_set_enabled(G_SIMPLE_ACTION(action), TRUE);
		g_assert_true(gtk_widget_get_sensitive(disabled));
		gtk_test_accessible_assert_state(GTK_ACCESSIBLE(disabled),
			GTK_ACCESSIBLE_STATE_DISABLED, FALSE);
		g_simple_action_set_enabled(G_SIMPLE_ACTION(action), FALSE);
		g_assert_false(gtk_widget_get_sensitive(disabled));
		gtk_test_accessible_assert_state(GTK_ACCESSIBLE(disabled),
			GTK_ACCESSIBLE_STATE_DISABLED, TRUE);
	}
	g_assert_true(gtk_accessible_get_accessible_role(
		GTK_ACCESSIBLE(sub)) == GTK_ACCESSIBLE_ROLE_MENU_ITEM);
	gtk_test_accessible_assert_property(GTK_ACCESSIBLE(sub),
		GTK_ACCESSIBLE_PROPERTY_HAS_POPUP, TRUE);
	gtk_test_accessible_assert_state(GTK_ACCESSIBLE(sub),
		GTK_ACCESSIBLE_STATE_EXPANDED, FALSE);

	send_key(root, GDK_KEY_Down, 0);
	send_key(root, GDK_KEY_Right, 0);
	child = menu_test_find_popover_with_label(test_window, "Leaf");
	g_assert_nonnull(child);
	gtk_test_accessible_assert_state(GTK_ACCESSIBLE(sub),
		GTK_ACCESSIBLE_STATE_EXPANDED, TRUE);
	send_key(child, GDK_KEY_Escape, 0);
	gtk_test_accessible_assert_state(GTK_ACCESSIBLE(sub),
		GTK_ACCESSIBLE_STATE_EXPANDED, FALSE);
	g_assert_false(gtk_widget_get_mapped(root));
	gtk_widget_unparent(root);
	g_object_unref(menu);
	g_object_unref(group);
}

static void test_multi_level_hover(void)
{
	GtkWidget *root = NULL, *sort, *list, *selection, *leaf, *middle;
	GSimpleActionGroup *group = make_action_group();
	GMenu *menu = g_menu_new(), *sort_menu = g_menu_new();
	GMenu *list_menu = g_menu_new(), *select_menu = g_menu_new();

	g_menu_append(list_menu, "By Title", "mw.test");
	g_menu_append(select_menu, "Select All", "mw.test");
	g_menu_append_submenu(sort_menu, "Sort List",
			      G_MENU_MODEL(list_menu));
	g_menu_append_submenu(sort_menu, "Selection",
			      G_MENU_MODEL(select_menu));
	g_menu_append_submenu(menu, "Sort", G_MENU_MODEL(sort_menu));

	activated = 0;
	util_menu_popup_flyout(&root, G_MENU_MODEL(menu), test_window,
			       G_ACTION_GROUP(group), 100, 100);
	menu_test_pump();
	sort = menu_test_find_button(root, "Sort");
	g_assert_nonnull(sort);
	menu_test_hover_button(sort);
	g_assert_nonnull(menu_test_find_popover_with_label(test_window, "Selection"));
	list = menu_test_find_button(menu_test_find_popover_with_label(test_window, "Sort List"),
			   "Sort List");
	g_assert_nonnull(list);
	menu_test_hover_button(list);
	leaf = menu_test_find_popover_with_label(test_window, "By Title");
	g_assert_nonnull(leaf);
	g_assert_true(gtk_widget_get_mapped(root));
	g_assert_true(gtk_widget_get_mapped(
		menu_test_find_popover_with_label(test_window, "Selection")));

	middle = menu_test_find_popover_with_label(test_window, "Selection");
	selection = menu_test_find_button(middle, "Selection");
	g_assert_nonnull(selection);
	menu_test_hover_button(selection);
	leaf = menu_test_find_popover_with_label(test_window, "Select All");
	g_assert_nonnull(leaf);
	g_assert_null(menu_test_find_popover_with_label(test_window, "By Title"));
	g_assert_true(gtk_widget_get_mapped(root));
	g_signal_emit_by_name(menu_test_find_button(leaf, "Select All"), "clicked");
	g_assert_cmpint(activated, ==, 1);
	menu_test_pump();
	g_assert_false(gtk_widget_get_mapped(root));
	gtk_widget_unparent(root);
	g_object_unref(menu);
	g_object_unref(sort_menu);
	g_object_unref(list_menu);
	g_object_unref(select_menu);
	g_object_unref(group);
}

static void test_hover_delay_and_leave_cancel(void)
{
	GtkWidget *root = NULL, *trigger;
	GSimpleActionGroup *group = make_action_group();
	GMenu *menu = g_menu_new(), *branch = g_menu_new();
	GtkEventController *motion;
	UtilFlyoutLevel *level;

	g_menu_append(branch, "Hover Leaf", "mw.test");
	g_menu_append_submenu(menu, "Hover", G_MENU_MODEL(branch));
	util_menu_popup_flyout(&root, G_MENU_MODEL(menu), test_window,
			       G_ACTION_GROUP(group), 100, 100);
	menu_test_pump();
	trigger = menu_test_find_button(root, "Hover");
	g_assert_nonnull(trigger);
	motion = menu_test_find_controller(trigger, GTK_TYPE_EVENT_CONTROLLER_MOTION);
	g_assert_nonnull(motion);
	level = g_object_get_data(G_OBJECT(root), "xmms-flyout-level");
	g_assert_nonnull(level);

	g_signal_emit_by_name(motion, "enter", 0.0, 0.0);
	g_assert_cmpuint(level->hover_tag, !=, 0);
	g_assert_null(menu_test_find_popover_with_label(test_window, "Hover Leaf"));
	g_signal_emit_by_name(motion, "leave");
	g_assert_cmpuint(level->hover_tag, ==, 0);
	while (g_main_context_iteration(NULL, FALSE))
		;
	g_assert_null(menu_test_find_popover_with_label(test_window, "Hover Leaf"));

	menu_test_hover_button(trigger);
	g_assert_nonnull(menu_test_find_popover_with_label(test_window, "Hover Leaf"));
	gtk_widget_unparent(root);
	g_object_unref(branch);
	g_object_unref(menu);
	g_object_unref(group);
}

static void test_main_menu_state(void)
{
	GSimpleActionGroup *group = g_simple_action_group_new();
	GSimpleAction *repeat = g_simple_action_new_stateful(
		"repeat", NULL, g_variant_new_boolean(TRUE));
	GSimpleAction *mode = g_simple_action_new_stateful(
		"mode", G_VARIANT_TYPE_INT32, g_variant_new_int32(1));
	GMenu *menu = g_menu_new();
	GMenuItem *item = g_menu_item_new("Repeat", "mw.repeat");
	GtkWidget *toggle, *radio, *root;

	g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(repeat));
	g_action_map_add_action(G_ACTION_MAP(group), G_ACTION(mode));
	g_menu_item_set_attribute(item, "accel", "s", "r");
	g_menu_append_item(menu, item);
	g_object_unref(item);
	item = g_menu_item_new("Scope", NULL);
	g_menu_item_set_action_and_target(item, "mw.mode", "i", 2);
	g_menu_append_item(menu, item);
	g_object_unref(item);
	util_menu_set_action_group("mw", G_ACTION_GROUP(group));
	util_menu_popup(menu, 100, 100);
	menu_test_pump();
	root = menu_test_find_popover_with_label(test_window, "Repeat");
	g_assert_nonnull(root);
	toggle = menu_test_find_button(root, "Repeat");
	radio = menu_test_find_button(root, "Scope");
	gtk_test_accessible_assert_role(toggle, GTK_ACCESSIBLE_ROLE_MENU_ITEM_CHECKBOX);
	gtk_test_accessible_assert_role(radio, GTK_ACCESSIBLE_ROLE_MENU_ITEM_RADIO);
	g_assert_true(menu_test_widget_has_label(toggle, "R"));
	g_assert_true(menu_test_widget_has_label(toggle, "✓"));
	g_assert_true(menu_test_widget_has_label(radio, "○"));
	g_simple_action_set_state(repeat, g_variant_new_boolean(FALSE));
	g_simple_action_set_state(mode, g_variant_new_int32(2));
	g_assert_false(menu_test_widget_has_label(toggle, "✓"));
	g_assert_true(menu_test_widget_has_label(radio, "●"));
	gtk_popover_popdown(GTK_POPOVER(root));
	menu_test_pump();
	gtk_widget_unparent(root);
	util_menu_set_action_group(NULL, NULL);
	g_object_unref(repeat);
	g_object_unref(mode);
	g_object_unref(group);
	g_object_unref(menu);
}

int main(int argc, char **argv)
{
	g_autofree gchar *dir = g_dir_make_tmp("menu-trace-XXXXXX", NULL);
	g_autofree gchar *path = g_build_filename(dir, "trace", NULL);

	g_assert_nonnull(dir);
	g_setenv("XMMS_TRACE", "1", TRUE);
	g_setenv("XMMS_TRACE_FILE", path, TRUE);
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_setenv("GSK_RENDERER", "cairo", TRUE);
	g_setenv("GTK_A11Y", "test", TRUE);
	gtk_init();
	g_test_init(&argc, &argv, NULL);
	test_ignore_frame_timings_warning();
	test_window = gtk_window_new();
	gtk_window_set_default_size(GTK_WINDOW(test_window), 275, 116);
	gtk_widget_show(test_window);
	while (!gtk_widget_get_mapped(test_window))
		g_main_context_iteration(NULL, TRUE);

	g_test_add_func("/menu-flyout/keyboard-navigation",
			test_keyboard_navigation);
	g_test_add_func("/menu-flyout/accessibility", test_accessibility);
	g_test_add_func("/menu-flyout/main-menu-state", test_main_menu_state);
	g_test_add_func("/menu-flyout/multi-level-hover",
			test_multi_level_hover);
	g_test_add_func("/menu-flyout/hover-delay-leave-cancel",
			test_hover_delay_and_leave_cancel);
	int result = g_test_run();
	g_remove(path);
	g_rmdir(dir);
	return result;
}
