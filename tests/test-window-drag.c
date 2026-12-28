/* SPDX-License-Identifier: GPL-2.0-or-later */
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

static GPid spawn_at_scale(const gchar *root, gint scale,
			   gboolean cover_only)
{
	GString *config = g_string_new(NULL);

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
	const gchar *arguments[] = { (const gchar *) XMMS_BINARY, NULL };
	gchar **environment;
	GPid child = 0;

	{
		gchar *text = g_string_free(config, FALSE);

		test_write_config(root, text);
		g_free(text);
	}
	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", root, TRUE);
	environment = g_environ_setenv(environment, "TMPDIR", root, TRUE);
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11",
				       TRUE);
	environment = g_environ_unsetenv(environment, "WAYLAND_DISPLAY");
	test_spawn_with_env(arguments, environment, NULL, NULL, &child);
	g_strfreev(environment);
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
	g_test_add_func("/window-drag/detached-playlist-scales",
			test_detached_playlist_drag_scales);
#else
	g_test_add_func("/cover-drag/detached-cover-scales",
			test_detached_cover_drag_scales);
#endif
	if (!test_start_xvfb("1280x1024x24", &xvfb_pid, &xvfb_display))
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
