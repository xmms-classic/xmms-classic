/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XTest.h>
#include <glib.h>

#include "test-spawn-common.h"
#include "test-x11-capture.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

#define WAIT_ATTEMPTS 200
#define WAIT_DELAY_US 20000

static gboolean boxes_equal(const TestWindowBox *a, const TestWindowBox *b)
{
	return a->x == b->x && a->y == b->y &&
	       a->width == b->width && a->height == b->height;
}

static TestWindowBox wait_settled_box(Display *display, Window window)
{
	TestWindowBox previous, current;
	gint stable = 0;
	guint attempt;

	memset(&previous, 0, sizeof(previous));
	for (attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		if (!test_measure_root_box(display, window, &current))
			continue;
		if (stable > 0 && boxes_equal(&previous, &current))
		{
			if (++stable >= 4)
				return current;
		}
		else
			stable = 1;
		previous = current;
		g_usleep(WAIT_DELAY_US);
	}
	g_assert_not_reached();
	return current;
}

static GPid spawn_config(const gchar *root, const gchar *text, const gchar *gdk_scale)
{
	const gchar *arguments[] = { (const gchar *) XMMS_BINARY, NULL };
	gchar **environment;
	GPid child = 0;

	test_write_config(root, text);
	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", root, TRUE);
	environment = g_environ_setenv(environment, "TMPDIR", root, TRUE);
	if (gdk_scale)
		environment = g_environ_setenv(environment, "GDK_SCALE", gdk_scale, TRUE);
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11",
				       TRUE);
	environment = g_environ_unsetenv(environment, "WAYLAND_DISPLAY");
	test_spawn_with_env(arguments, environment, NULL, NULL, &child);
	g_strfreev(environment);
	return child;
}

static GPid spawn_at_scale(const gchar *root, gint scale,
			   gboolean cover_only)
{
	GString *config = g_string_new(NULL);
	GPid child;

	g_string_append_printf(config,
		"[xmms]\n"
		"window_scale=%d\n"
		"skin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\n"
		"skin_scale=%d.0\n"
		"snap_windows=FALSE\n"
		"player_visible=TRUE\n"
		"player_x=900\n"
		"player_y=900\n"
		"equalizer_visible=FALSE\n"
		"playlist_visible=%s\n"
		"playlist_x=300\n"
		"playlist_y=400\n"
		"playlist_width=300\n"
		"playlist_height=120\n",
		scale, scale, cover_only ? "FALSE" : "TRUE");
	if (cover_only)
		g_string_append(config,
			"enabled_gplugins=libcoverviewerxp.so\n"
			"[coverviewerxp]\n"
			"coverviewerxp_default_applied=TRUE\n"
			"auto_hide=FALSE\n"
			"window_x=20\nwindow_y=20\n"
			"window_width=250\nwindow_height=230\n");
	child = spawn_config(root, config->str, NULL);
	g_string_free(config, TRUE);
	return child;
}

static void fake_pointer(Display *display, gint x, gint y)
{
	XTestFakeMotionEvent(display, -1, x, y, CurrentTime);
	XSync(display, False);
}

static void fake_button(Display *display, gboolean press)
{
	XTestFakeButtonEvent(display, 1, press, CurrentTime);
	XSync(display, False);
}

static TestWindowBox wait_for_box(Display *display, Window window,
				  const TestWindowBox *want)
{
	TestWindowBox current;

	memset(&current, 0, sizeof (current));
	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		if (test_measure_root_box(display, window, &current) &&
		    boxes_equal(&current, want))
			return current;
		g_usleep(WAIT_DELAY_US);
	}
	g_assert_true(test_measure_root_box(display, window, &current) &&
		      boxes_equal(&current, want));
	return current;
}

static void slow_drag(Display *display, Window window, TestWindowBox start,
		      gint dx, gint dy, TestWindowBox *result)
{
	TestWindowBox want = start, moved;

	want.x += dx;
	want.y += dy;
	fake_pointer(display, start.x + 100, start.y + 5);
	g_usleep(60000);
	fake_button(display, TRUE);
	g_usleep(150000);
	fake_pointer(display, start.x + 100 + dx, start.y + 5 + dy);
	moved = wait_for_box(display, window, &want);
	fake_button(display, FALSE);
	*result = wait_settled_box(display, window);
	g_assert_true(boxes_equal(&moved, result));
}

static void fast_drag(Display *display, Window window, TestWindowBox start,
		      gint dx, gint dy, TestWindowBox *result)
{
	TestWindowBox want = start, moved;

	want.x += dx;
	want.y += dy;
	fake_pointer(display, start.x + 100, start.y + 5);
	g_usleep(60000);
	XTestFakeButtonEvent(display, 1, True, CurrentTime);
	XTestFakeMotionEvent(display, -1, start.x + 100 + dx,
			     start.y + 5 + dy, CurrentTime);
	XSync(display, False);
	moved = wait_for_box(display, window, &want);
	XTestFakeButtonEvent(display, 1, False, CurrentTime);
	XSync(display, False);
	*result = wait_settled_box(display, window);
	g_assert_true(boxes_equal(&moved, result));
}

static void check_continuous_drag(Display *display, Window window,
				  TestWindowBox start)
{
	XEvent event;
	gint last = start.x;

	XSelectInput(display, window, StructureNotifyMask);
	fake_pointer(display, start.x + 100, start.y + 5);
	fake_button(display, TRUE);
	g_usleep(60000);
	for (int pass = 0; pass < 2; pass++)
	{
		int step = pass ? -120 : 120;
		int end = last + step * 2;

		/* Queue both motions against the same window origin. */
		XGrabServer(display);
		fake_pointer(display, last + 100 + step, start.y + 5);
		g_usleep(40000);
		fake_pointer(display, end + 100, start.y + 5);
		XUngrabServer(display);
		XSync(display, False);
		wait_settled_box(display, window);
		while (XCheckTypedWindowEvent(display, window, ConfigureNotify, &event))
		{
			g_assert_cmpint(event.xconfigure.x, >=, MIN(last, end));
			g_assert_cmpint(event.xconfigure.x, <=, MAX(last, end));
			last = event.xconfigure.x;
		}
		g_assert_cmpint(last, ==, end);
	}
	fake_button(display, FALSE);
}

static Window map_partial_obstacle(Display *display, TestWindowBox box)
{
	XSetWindowAttributes attrs = {
		.override_redirect = True,
		.background_pixel = 0x808080,
	};
	Window obstacle;

	obstacle = XCreateWindow(display, DefaultRootWindow(display),
				 box.x + box.width / 2, box.y,
				 box.width / 2, box.height, 0,
				 CopyFromParent, InputOutput, CopyFromParent,
				 CWOverrideRedirect | CWBackPixel, &attrs);
	XMapRaised(display, obstacle);
	XSync(display, False);
	return obstacle;
}

static void covered_drag(Display *display, Window window, TestWindowBox start,
			 gint dx, gint dy)
{
	TestWindowBox want = start, moved;
	Window obstacle;

	want.x += dx;
	want.y += dy;
	fake_pointer(display, start.x + 100, start.y + 5);
	fake_button(display, TRUE);
	g_usleep(60000);
	obstacle = map_partial_obstacle(display, start);
	fake_pointer(display, start.x + 100 + dx, start.y + 5 + dy);
	(void) wait_for_box(display, window, &want);
	XDestroyWindow(display, obstacle);
	XSync(display, False);
	fake_button(display, FALSE);
	moved = wait_settled_box(display, window);
	g_assert_true(boxes_equal(&moved, &want));
}

#ifndef TEST_COVER_ONLY
static void check_playlist_track(Display *display, Window playlist, gint scale)
{
	XImage *image;

	test_wait_for_stable_frame(display, playlist, &image);
	g_assert_nonnull(image);
	g_assert_cmpint(image->height, ==, 120 * scale);
	/* The last four rows repeat the start of the preceding 29-row tile. */
	for (int y = 78 * scale; y < 82 * scale; y++)
		for (int x = image->width - 19 * scale; x < image->width; x++)
			g_assert_cmphex(XGetPixel(image, x, y), ==,
					XGetPixel(image, x, y - 29 * scale));
	XDestroyImage(image);
}

static void test_detached_playlist_drag_scales(void)
{
	gint scale;

	for (scale = 1; scale <= 3; scale++)
	{
		gchar *root = g_dir_make_tmp("xmms-window-drag-XXXXXX", NULL);
		Display *display = XOpenDisplay(NULL);
		GPid child = spawn_at_scale(root, scale, FALSE);
		Window playlist;
		TestWindowBox start, slow, fast;

		g_assert_nonnull(display);
		XSetErrorHandler(test_record_x_error);
		test_reset_x_error();
		playlist = test_wait_for_window_attempts(display,
							 "XMMS Playlist",
							 WAIT_ATTEMPTS);
		start = wait_settled_box(display, playlist);
		check_playlist_track(display, playlist, scale);
		slow_drag(display, playlist, start, 40, 30, &slow);
		fast_drag(display, playlist, slow, -40, -30, &fast);
		g_assert_true(boxes_equal(&start, &fast));
		if (scale == 1)
			check_continuous_drag(display, playlist, start);
		covered_drag(display, playlist, start, 40, 30);
		g_assert_cmpint(test_unexpected_x_error, ==, 0);
		test_terminate_child_attempts(child, WAIT_ATTEMPTS,
					      WAIT_DELAY_US);
		XCloseDisplay(display);
		test_remove_tree(root);
		g_free(root);
	}
}

#endif

#ifdef TEST_COVER_ONLY
static void reserve_top_bar(Display *display, int height)
{
	Window root = DefaultRootWindow(display);
	Window wm = XCreateSimpleWindow(display, root, 0, 0, 1, 1, 0, 0, 0);
	Atom check = XInternAtom(display, "_NET_SUPPORTING_WM_CHECK", False);
	Atom supported = XInternAtom(display, "_NET_SUPPORTED", False);
	Atom area = XInternAtom(display, "_NET_WORKAREA", False);
	Screen *screen = DefaultScreenOfDisplay(display);
	long rect[] = {
		0, height, WidthOfScreen(screen), HeightOfScreen(screen) - height
	};

	XChangeProperty(display, wm, check, XA_WINDOW, 32, PropModeReplace,
			(unsigned char *) &wm, 1);
	XChangeProperty(display, root, check, XA_WINDOW, 32, PropModeReplace,
			(unsigned char *) &wm, 1);
	XChangeProperty(display, root, supported, XA_ATOM, 32, PropModeReplace,
			(unsigned char *) &area, 1);
	XChangeProperty(display, root, area, XA_CARDINAL, 32, PropModeReplace,
			(unsigned char *) rect, 4);
	XSync(display, False);
}

static void test_group_at_top_bar(void)
{
	const char *titles[] = {
		"XMMS", "XMMS Equalizer", "CoverViewerXP", "XMMS Playlist"
	};
	const TestWindowBox boxes[] = {
		{ 100, 200, 550, 232 }, { 100, 432, 550, 232 },
		{ 650, 200, 550, 464 }, { 100, 664, 1100, 290 }
	};
	Window windows[G_N_ELEMENTS(boxes)];
	TestWindowBox actual[G_N_ELEMENTS(boxes)];
	/* Pointer y and player y: snap, push past the bar, then return. */
	const int path[][2] = {
		{ 80, 64 }, { 76, 64 }, { 20, 64 }, { 1, 64 }, { 212, 200 }
	};
	gchar *root = g_dir_make_tmp("xmms-top-bar-XXXXXX", NULL);
	Display *display = XOpenDisplay(NULL);
	GPid child;

	g_assert_nonnull(display);
	reserve_top_bar(display, 64);
	child = spawn_config(root,
		"[xmms]\nwindow_scale=2\nskin_autoscale=FALSE\nskin_scale=2.0\n"
		"snap_windows=TRUE\nsnap_distance=10\nsave_window_position=TRUE\n"
		"player_visible=TRUE\nplayer_x=100\nplayer_y=200\n"
		"equalizer_visible=TRUE\nequalizer_x=100\nequalizer_y=432\n"
		"playlist_visible=TRUE\nplaylist_x=100\nplaylist_y=664\n"
		"playlist_width=550\nplaylist_height=145\n"
		"enabled_gplugins=libcoverviewerxp.so\n[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\nauto_hide=FALSE\n"
		"window_x=650\nwindow_y=200\nwindow_width=275\nwindow_height=232\n", "2");
	for (guint i = 0; i < G_N_ELEMENTS(windows); i++)
	{
		windows[i] = test_wait_for_window_attempts(display, titles[i], WAIT_ATTEMPTS);
		g_assert_cmpuint(windows[i], !=, None);
	}
	g_assert_true(test_wait_for_stable_boxes(display, windows, G_N_ELEMENTS(windows),
						 actual, 4, WAIT_ATTEMPTS));
	for (guint i = 0; i < G_N_ELEMENTS(windows); i++)
		g_assert_true(boxes_equal(&actual[i], &boxes[i]));
	fake_pointer(display, 300, 212);
	g_usleep(60000);
	fake_button(display, TRUE);
	g_usleep(60000);
	for (guint j = 0; j < G_N_ELEMENTS(path); j++)
	{
		int dy = path[j][1] - boxes[0].y;

		fake_pointer(display, 300, path[j][0]);
		g_assert_true(test_wait_for_stable_boxes(display, windows, G_N_ELEMENTS(windows),
							 actual, 4, WAIT_ATTEMPTS));
		for (guint i = 0; i < G_N_ELEMENTS(windows); i++)
		{
			g_assert_cmpint(actual[i].y, ==, boxes[i].y + dy);
			g_assert_cmpint(actual[i].x, ==, boxes[i].x);
		}
	}
	fake_button(display, FALSE);
	test_terminate_child_attempts(child, WAIT_ATTEMPTS, WAIT_DELAY_US);
	XCloseDisplay(display);
	test_remove_tree(root);
	g_free(root);
}

static void test_detached_cover_drag_scales(void)
{
	gint scale;

	for (scale = 1; scale <= 3; scale++)
	{
		gchar *root = g_dir_make_tmp("xmms-cover-drag-XXXXXX", NULL);
		Display *display = XOpenDisplay(NULL);
		GPid child = spawn_at_scale(root, scale, TRUE);
		Window cover;
		TestWindowBox start, slow, fast;

		g_assert_nonnull(display);
		XSetErrorHandler(test_record_x_error);
		test_reset_x_error();
		cover = test_wait_for_window_attempts(display,
						      "CoverViewerXP",
						      WAIT_ATTEMPTS);
		g_assert_cmpuint(cover, !=, None);
		{
			Window main_win = test_wait_for_window_attempts(
				display, "XMMS", WAIT_ATTEMPTS);
			TestWindowBox main_box = wait_settled_box(display,
								  main_win);

			(void) main_box;
		}
		start = wait_settled_box(display, cover);
		slow_drag(display, cover, start, 40, 30, &slow);
		fast_drag(display, cover, slow, -40, -30, &fast);
		g_assert_true(boxes_equal(&start, &fast));
		if (scale == 1)
			check_continuous_drag(display, cover, start);
		g_assert_cmpint(test_unexpected_x_error, ==, 0);
		test_terminate_child_attempts(child, WAIT_ATTEMPTS,
					      WAIT_DELAY_US);
		XCloseDisplay(display);
		test_remove_tree(root);
		g_free(root);
	}
}

#endif

int main(int argc, char **argv)
{
	GPid xvfb_pid = 0;
	gchar *xvfb_display = NULL;
	int result;

	g_test_init(&argc, &argv, NULL);
#ifndef TEST_COVER_ONLY
	const char *geometry = "1280x1024x24";

	g_test_add_func("/window-drag/detached-playlist-scales",
			test_detached_playlist_drag_scales);
#else
	const char *geometry = "2560x2048x24";

	g_test_add_func("/cover-drag/detached-cover-scales",
			test_detached_cover_drag_scales);
	g_test_add_func("/cover-drag/group-at-top-bar", test_group_at_top_bar);
#endif
	if (!test_start_xvfb(geometry, &xvfb_pid, &xvfb_display))
	{
		g_print("SKIP: Xvfb is not available\n");
		return 77;
	}
	g_setenv("DISPLAY", xvfb_display, TRUE);
	result = g_test_run();
	test_terminate_child_attempts(xvfb_pid, WAIT_ATTEMPTS, WAIT_DELAY_US);
	g_free(xvfb_display);
	return result;
}
