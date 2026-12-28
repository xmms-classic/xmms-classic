/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "xmms/xmms.h"

Config cfg;

static Display *test_display(void)
{
	return GDK_DISPLAY_XDISPLAY(gdk_display_get_default());
}

static void pump_events(void)
{
	while (g_main_context_iteration(NULL, FALSE))
		;
}

static void map_test_window(GtkWidget *window, gint x, gint y)
{
	gint attempt;

	gtk_window_set_default_size(GTK_WINDOW(window), 200, 100);
	dock_set_uposition(window, x, y);
	gtk_window_present(GTK_WINDOW(window));
	for (attempt = 0; attempt < 100; attempt++)
	{
		pump_events();
		if (gtk_widget_get_mapped(window))
			break;
		g_usleep(1000);
	}
	g_assert_true(gtk_widget_get_mapped(window));
	XSync(test_display(), False);
}

static void warp_pointer(gint x, gint y)
{
	XWarpPointer(test_display(), None,
		     DefaultRootWindow(test_display()), 0, 0, 0, 0, x, y);
	XSync(test_display(), False);
}

static void widget_position(GtkWidget *window, gint *x, gint *y)
{
	pump_events();
	XSync(test_display(), False);
	dock_get_widget_pos(window, x, y);
}

static WidgetEvent press_event(guint button, gint root_x, gint root_y)
{
	WidgetEvent event = { 0 };

	event.type = WIDGET_EVENT_PRESS;
	event.button = button;
	event.n_press = 1;
	event.x_root = root_x;
	event.y_root = root_y;
	return event;
}

static WidgetEvent motion_event(gint root_x, gint root_y)
{
	WidgetEvent event = { 0 };

	event.type = WIDGET_EVENT_MOTION;
	event.state = GDK_BUTTON1_MASK;
	event.x_root = root_x;
	event.y_root = root_y;
	return event;
}

static void test_press_grab_point_survives_coincident_motion(void)
{
	GtkWidget *window = gtk_window_new();
	GList *windows = dock_add_window(NULL, window);
	WidgetEvent press;
	WidgetEvent motion;
	gint x, y;

	cfg.snap_windows = FALSE;
	warp_pointer(150, 110);
	map_test_window(window, 100, 100);
	press = press_event(1, 150, 110);
	warp_pointer(170, 120);
	dock_move_press(windows, window, &press, FALSE);
	widget_position(window, &x, &y);
	g_assert_cmpint(x, ==, 100);
	g_assert_cmpint(y, ==, 100);
	motion = motion_event(170, 120);
	dock_move_motion(window, &motion);
	widget_position(window, &x, &y);
	g_assert_cmpint(x, ==, 120);
	g_assert_cmpint(y, ==, 110);
	dock_move_release(window);
	gtk_window_destroy(GTK_WINDOW(window));
	g_list_free(windows);
}

static void test_fast_and_slow_first_motion_match(void)
{
	GtkWidget *fast = gtk_window_new();
	GtkWidget *slow = gtk_window_new();
	GList *windows = dock_add_window(NULL, fast);
	WidgetEvent press_fast, press_slow;
	WidgetEvent motion_fast, motion_slow;
	gint fx, fy, sx, sy;

	cfg.snap_windows = FALSE;
	windows = dock_add_window(windows, slow);
	map_test_window(fast, 100, 100);
	map_test_window(slow, 100, 300);

	warp_pointer(150, 110);
	press_fast = press_event(1, 150, 110);
	warp_pointer(190, 130);
	dock_move_press(windows, fast, &press_fast, FALSE);
	motion_fast = motion_event(190, 130);
	dock_move_motion(fast, &motion_fast);
	widget_position(fast, &fx, &fy);

	warp_pointer(150, 310);
	press_slow = press_event(1, 150, 310);
	dock_move_press(windows, slow, &press_slow, FALSE);
	warp_pointer(190, 330);
	motion_slow = motion_event(190, 330);
	dock_move_motion(slow, &motion_slow);
	widget_position(slow, &sx, &sy);

	g_assert_cmpint(fx - 100, ==, sx - 100);
	g_assert_cmpint(fy - 100, ==, sy - 300);
	g_assert_cmpint(fx, ==, 140);
	g_assert_cmpint(fy, ==, 120);
	g_assert_cmpint(sx, ==, 140);
	g_assert_cmpint(sy, ==, 320);
	dock_move_release(fast);
	dock_move_release(slow);
	gtk_window_destroy(GTK_WINDOW(fast));
	gtk_window_destroy(GTK_WINDOW(slow));
	g_list_free(windows);
}

static void test_moving_away_from_edge_does_not_snap_back(void)
{
	GtkWidget *window = gtk_window_new();
	GList *windows = dock_add_window(NULL, window);
	WidgetEvent press, motion;
	gint x, y;

	cfg.snap_windows = TRUE;
	cfg.snap_distance = 10;
	map_test_window(window, 0, 200);
	warp_pointer(50, 210);
	press = press_event(1, 50, 210);
	dock_move_press(windows, window, &press, FALSE);
	warp_pointer(55, 210);
	motion = motion_event(55, 210);
	dock_move_motion(window, &motion);
	widget_position(window, &x, &y);
	g_assert_cmpint(x, ==, 5);
	g_assert_cmpint(y, ==, 200);
	dock_move_release(window);

	dock_set_uposition(window, 15, 200);
	XSync(test_display(), False);
	warp_pointer(65, 210);
	press = press_event(1, 65, 210);
	dock_move_press(windows, window, &press, FALSE);
	warp_pointer(57, 210);
	motion = motion_event(57, 210);
	dock_move_motion(window, &motion);
	widget_position(window, &x, &y);
	g_assert_cmpint(x, ==, 0);
	g_assert_cmpint(y, ==, 200);
	dock_move_release(window);
	gtk_window_destroy(GTK_WINDOW(window));
	g_list_free(windows);
}

static void test_group_at_screen_edges(void)
{
	GtkWidget *player = gtk_window_new(), *left = gtk_window_new();
	GtkWidget *below = gtk_window_new();
	GList *windows = dock_add_window(NULL, player);
	WidgetEvent press = press_event(1, 350, 210);
	Screen *screen = DefaultScreenOfDisplay(test_display());
	gint w = WidthOfScreen(screen), h = HeightOfScreen(screen);
	const gint path[][4] = {
		{ w - 20, h - 20, w - 200, h - 200 },
		{ w - 1, h - 1, w - 200, h - 200 },
		{ 350, h - 1, 300, h - 200 },
		{ 1, h - 1, 200, h - 200 },
		{ 1, 1, 200, 0 },
		{ w - 1, 1, w - 200, 0 },
		{ 350, 210, 300, 200 }
	};

	windows = dock_add_window(windows, left);
	windows = dock_add_window(windows, below);
	map_test_window(player, 300, 200);
	map_test_window(left, 100, 200);
	map_test_window(below, 300, 300);
	cfg.snap_distance = 10;
	for (int snap = 0; snap <= 1; snap++)
	{
		cfg.snap_windows = snap;
		dock_move_press(windows, player, &press, TRUE);
		for (guint i = 0; i < G_N_ELEMENTS(path); i++)
		{
			WidgetEvent motion = motion_event(path[i][0], path[i][1]);
			gint x, y;

			dock_move_motion(player, &motion);
			widget_position(player, &x, &y);
			g_assert_cmpint(x, ==, path[i][2]);
			g_assert_cmpint(y, ==, path[i][3]);
			widget_position(left, &x, &y);
			g_assert_cmpint(x, ==, path[i][2] - 200);
			g_assert_cmpint(y, ==, path[i][3]);
			widget_position(below, &x, &y);
			g_assert_cmpint(x, ==, path[i][2]);
			g_assert_cmpint(y, ==, path[i][3] + 100);
		}
		dock_move_release(player);
	}
	gtk_window_destroy(GTK_WINDOW(player));
	gtk_window_destroy(GTK_WINDOW(left));
	gtk_window_destroy(GTK_WINDOW(below));
	g_list_free(windows);
}

static void test_drag_across_neighbor(void)
{
	GtkWidget *window = gtk_window_new(), *neighbor = gtk_window_new();
	GList *windows = dock_add_window(NULL, window);
	WidgetEvent press = press_event(1, 150, 210);
	const gint path[][4] = {
		/* Pointer displacement, then expected window position. */
		{ 105, 0, 200, 200 },
		{ 105, 30, 200, 230 },
		{ 110, 30, 210, 230 },
		{ 96, 30, 200, 230 },
		{ 100, 30, 200, 230 },
		{ 104, 30, 200, 230 },
		{ 50, 30, 150, 230 }
	};
	guint i;

	cfg.snap_windows = TRUE;
	cfg.snap_distance = 10;
	windows = dock_add_window(windows, neighbor);
	map_test_window(window, 100, 200);
	map_test_window(neighbor, 400, 200);
	dock_move_press(windows, window, &press, FALSE);
	for (i = 0; i < G_N_ELEMENTS(path); i++)
	{
		WidgetEvent motion = motion_event(150 + path[i][0], 210 + path[i][1]);
		gint x, y;

		dock_move_motion(window, &motion);
		widget_position(window, &x, &y);
		g_assert_cmpint(x, ==, path[i][2]);
		g_assert_cmpint(y, ==, path[i][3]);
		widget_position(neighbor, &x, &y);
		g_assert_cmpint(x, ==, 400);
		g_assert_cmpint(y, ==, 200);
	}
	dock_move_release(window);
	gtk_window_destroy(GTK_WINDOW(window));
	gtk_window_destroy(GTK_WINDOW(neighbor));
	g_list_free(windows);
}

static void test_drag_from_nearby_edge(void)
{
	GtkWidget *window = gtk_window_new(), *neighbor = gtk_window_new();
	GList *windows = dock_add_window(NULL, window);
	WidgetEvent press = press_event(1, 245, 210);
	WidgetEvent motion;
	gint x, y;

	cfg.snap_windows = TRUE;
	cfg.snap_distance = 10;
	windows = dock_add_window(windows, neighbor);
	map_test_window(window, 195, 200);
	map_test_window(neighbor, 400, 200);
	dock_move_press(windows, window, &press, FALSE);
	motion = motion_event(243, 210);
	dock_move_motion(window, &motion);
	widget_position(window, &x, &y);
	g_assert_cmpint(x, ==, 193);
	motion = motion_event(244, 210);
	dock_move_motion(window, &motion);
	widget_position(window, &x, &y);
	g_assert_cmpint(x, ==, 200);
	dock_move_release(window);

	press = press_event(1, 250, 210);
	dock_move_press(windows, window, &press, FALSE);
	motion = motion_event(248, 210);
	dock_move_motion(window, &motion);
	widget_position(window, &x, &y);
	g_assert_cmpint(x, ==, 198);
	dock_move_release(window);
	gtk_window_destroy(GTK_WINDOW(window));
	gtk_window_destroy(GTK_WINDOW(neighbor));
	g_list_free(windows);
}

static void test_interrupted_drag_discards_offsets(void)
{
	GtkWidget *window = gtk_window_new();
	GList *windows = dock_add_window(NULL, window);
	WidgetEvent press, motion;
	gint x, y;

	cfg.snap_windows = FALSE;
	map_test_window(window, 100, 100);
	warp_pointer(110, 110);
	press = press_event(1, 110, 110);
	dock_move_press(windows, window, &press, FALSE);
	warp_pointer(160, 140);
	motion = motion_event(160, 140);
	dock_move_motion(window, &motion);
	widget_position(window, &x, &y);
	g_assert_cmpint(x, ==, 150);
	g_assert_cmpint(y, ==, 130);
	motion = (WidgetEvent) { 0 };
	dock_move_motion(window, &motion);
	g_assert_false(dock_is_moving(window));
	widget_position(window, &x, &y);
	g_assert_cmpint(x, ==, 150);
	g_assert_cmpint(y, ==, 130);

	warp_pointer(330, 170);
	press = press_event(1, 330, 170);
	dock_move_press(windows, window, &press, FALSE);
	warp_pointer(350, 175);
	motion = motion_event(350, 175);
	dock_move_motion(window, &motion);
	widget_position(window, &x, &y);
	g_assert_cmpint(x, ==, 170);
	g_assert_cmpint(y, ==, 135);
	dock_move_release(window);
	gtk_window_destroy(GTK_WINDOW(window));
	g_list_free(windows);
}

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

static gboolean cancel_cb_called;
static gboolean cancel_cb_cancelled;

static void record_cancel_cb(GtkWidget *widget, gboolean cancelled)
{
	(void) widget;
	cancel_cb_called = TRUE;
	cancel_cb_cancelled = cancelled;
}

static void test_cancel_move_discards_drag(void)
{
	GtkWidget *window = gtk_window_new();
	GList *windows = dock_add_window(NULL, window);
	WidgetEvent press, motion;
	gint x, y;

	cfg.snap_windows = FALSE;
	cancel_cb_called = FALSE;
	cancel_cb_cancelled = FALSE;
	dock_set_move_end_callback(record_cancel_cb);
	map_test_window(window, 100, 100);
	warp_pointer(110, 110);
	press = press_event(1, 110, 110);
	dock_move_press(windows, window, &press, FALSE);
	warp_pointer(160, 140);
	motion = motion_event(160, 140);
	dock_move_motion(window, &motion);
	widget_position(window, &x, &y);
	g_assert_cmpint(x, ==, 150);
	g_assert_cmpint(y, ==, 130);
	dock_cancel_move();
	g_assert_false(dock_is_moving(window));
	g_assert_true(cancel_cb_called);
	g_assert_true(cancel_cb_cancelled);
	widget_position(window, &x, &y);
	g_assert_cmpint(x, ==, 150);
	g_assert_cmpint(y, ==, 130);
	warp_pointer(220, 220);
	motion = motion_event(220, 220);
	dock_move_motion(window, &motion);
	widget_position(window, &x, &y);
	g_assert_cmpint(x, ==, 150);
	g_assert_cmpint(y, ==, 130);
	dock_set_move_end_callback(NULL);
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
	g_test_add_func("/dock-move/group-at-screen-edges", test_group_at_screen_edges);
	g_test_add_func("/dock-move/click-cancellation", test_click_cancellation);
	g_test_add_func("/dock-move/press-grab-point-coincident-motion",
			test_press_grab_point_survives_coincident_motion);
	g_test_add_func("/dock-move/fast-slow-first-motion",
			test_fast_and_slow_first_motion_match);
	g_test_add_func("/dock-move/away-from-edge",
			test_moving_away_from_edge_does_not_snap_back);
	g_test_add_func("/dock-move/across-neighbor", test_drag_across_neighbor);
	g_test_add_func("/dock-move/from-nearby-edge", test_drag_from_nearby_edge);
	g_test_add_func("/dock-move/interrupted-offsets",
			test_interrupted_drag_discards_offsets);
	g_test_add_func("/dock-move/cancel-move-callback",
			test_cancel_move_discards_drag);
	g_test_add_func("/dock-move/interrupted", test_interrupted_move);
	return g_test_run();
}
