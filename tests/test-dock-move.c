/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "xmms/xmms.h"

Config cfg;

static void test_click_cancellation(void)
{
	GtkWidget *window = gtk_window_new();
	GList *windows = dock_add_window(NULL, window);
	WidgetEvent press = { .button = 1 };
	GListModel *controllers;
	GtkEventController *click;

	gtk_window_present(GTK_WINDOW(window));
	widget_connect_click_full(window, NULL, NULL, dock_move_cancel, NULL);
	controllers = gtk_widget_observe_controllers(window);
	click = g_list_model_get_item(controllers, 0);
	g_assert_true(GTK_IS_GESTURE_CLICK(click));
	dock_move_press(windows, window, &press, FALSE);
	g_assert_true(dock_is_moving(window));
	g_signal_emit_by_name(click, "cancel", NULL);
	g_assert_false(dock_is_moving(window));
	dock_move_press(windows, window, &press, FALSE);
	g_signal_emit_by_name(click, "unpaired-release", 3.0, 7.0, 3u, NULL);
	g_assert_true(dock_is_moving(window));
	g_signal_emit_by_name(click, "unpaired-release", 3.0, 7.0, 1u, NULL);
	g_assert_false(dock_is_moving(window));
	g_object_unref(click);
	g_object_unref(controllers);
	gtk_window_destroy(GTK_WINDOW(window));
	g_list_free(windows);
}

static void test_interrupted_move(void)
{
	GtkWidget *player = gtk_window_new();
	GtkWidget *cover = gtk_window_new();
	GList *windows = dock_add_window(NULL, player);
	WidgetEvent press = { .button = 1 };
	WidgetEvent motion = { 0 };

	windows = dock_add_window(windows, cover);
	gtk_window_present(GTK_WINDOW(player));
	gtk_window_present(GTK_WINDOW(cover));
	dock_move_press(windows, cover, &press, FALSE);
	g_assert_true(dock_is_moving(cover));
	dock_move_motion(cover, &motion);
	g_assert_false(dock_is_moving(cover));

	dock_move_press(windows, cover, &press, FALSE);
	dock_move_press(windows, player, &press, TRUE);
	g_assert_false(dock_is_moving(cover));
	g_assert_true(dock_is_moving(player));
	gtk_widget_set_visible(player, FALSE);
	g_assert_false(dock_is_moving(player));

	gtk_window_present(GTK_WINDOW(player));
	dock_move_press(windows, player, &press, TRUE);
	g_assert_true(dock_is_moving(player));
	windows = dock_remove_window(windows, cover);
	g_assert_true(dock_is_moving(player));
	dock_move_press(windows, player, &press, TRUE);
	dock_move_release(player);
	dock_move_press(windows, player, &press, FALSE);
	g_assert_true(dock_is_moving(player));
	windows = dock_remove_window(windows, player);
	g_assert_false(dock_is_moving(player));
	windows = dock_add_window(windows, player);
	dock_move_press(windows, player, &press, TRUE);
	g_assert_true(dock_is_moving(player));
	windows = dock_remove_window(windows, player);
	g_assert_false(dock_is_moving(player));
	gtk_window_destroy(GTK_WINDOW(cover));
	gtk_window_destroy(GTK_WINDOW(player));
	g_list_free(windows);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	gtk_init();
	g_test_add_func("/dock-move/click-cancellation", test_click_cancellation);
	g_test_add_func("/dock-move/interrupted", test_interrupted_move);
	return g_test_run();
}
