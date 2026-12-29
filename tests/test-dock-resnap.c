#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>
#include <glib.h>
#include <string.h>

#include "test-spawn-common.h"
#include "test-x11-capture.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

#define SUITE_WAIT_ATTEMPTS 100
#define SUITE_WAIT_DELAY_US 20000

#define VERTICAL_CHAIN_CONFIG \
	"[xmms]\n" \
	"player_x=20\n" \
	"player_y=20\n" \
	"equalizer_x=20\n" \
	"equalizer_y=136\n" \
	"playlist_x=20\n" \
	"playlist_y=252\n" \
	"playlist_width=300\n" \
	"playlist_height=232\n" \
	"playlist_visible=TRUE\n" \
	"equalizer_visible=TRUE\n" \
	"window_scale=1\n"

#define SINGLE_CHAIN_CONFIG \
	VERTICAL_CHAIN_CONFIG \
	"skin_scale=1.0\n" \
	"skin_autoscale=FALSE\n"

#define TRIPLE_CHAIN_CONFIG \
	"[xmms]\n" \
	"player_x=20\n" \
	"player_y=20\n" \
	"equalizer_x=20\n" \
	"equalizer_y=136\n" \
	"playlist_x=20\n" \
	"playlist_y=252\n" \
	"playlist_width=300\n" \
	"playlist_height=232\n" \
	"skin_scale=3.0\n" \
	"window_scale=1\n" \
	"playlist_visible=TRUE\n" \
	"equalizer_visible=TRUE\n"

static void terminate_child(GPid child)
{
	test_terminate_child_attempts(child, SUITE_WAIT_ATTEMPTS,
				      SUITE_WAIT_DELAY_US);
}

static Window wait_for_window(Display *display, const gchar *title)
{
	return test_wait_for_window_attempts(display, title,
					     SUITE_WAIT_ATTEMPTS);
}

static void wait_for_settled_layout(Display *display, Window main_window,
				    Window eq_window, Window playlist_window,
				    TestWindowBox *main_box,
				    TestWindowBox *eq_box,
				    TestWindowBox *playlist_box)
{
	Window windows[3] = { main_window, eq_window, playlist_window };
	TestWindowBox *boxes[3] = { main_box, eq_box, playlist_box };
	XWindowAttributes previous[3];
	XWindowAttributes current;
	gint stable_reads = 0;
	gint attempt, i;

	memset(previous, 0, sizeof(previous));
	memset(&current, 0, sizeof(current));

	for (attempt = 0; attempt < SUITE_WAIT_ATTEMPTS; attempt++)
	{
		gboolean same = TRUE;

		for (i = 0; i < 3; i++)
		{
			if (windows[i] == None ||
			    !XGetWindowAttributes(display, windows[i],
						  &current))
			{
				same = FALSE;
				continue;
			}
			if (current.x != previous[i].x ||
			    current.y != previous[i].y ||
			    current.width != previous[i].width ||
			    current.height != previous[i].height)
				same = FALSE;
			previous[i] = current;
			boxes[i]->x = current.x;
			boxes[i]->y = current.y;
			boxes[i]->width = current.width;
			boxes[i]->height = current.height;
		}
		stable_reads = same ? stable_reads + 1 : 0;
		if (stable_reads >= 10)
			return;
		g_usleep(SUITE_WAIT_DELAY_US);
	}
}

static void send_ctrl_d(Display *display, Window window)
{
	KeyCode control, d;

	XSetInputFocus(display, window, RevertToParent, CurrentTime);
	control = XKeysymToKeycode(display, XK_Control_L);
	d = XKeysymToKeycode(display, XK_d);
	XTestFakeKeyEvent(display, control, True, CurrentTime);
	XTestFakeKeyEvent(display, d, True, CurrentTime);
	XTestFakeKeyEvent(display, d, False, CurrentTime);
	XTestFakeKeyEvent(display, control, False, CurrentTime);
	XSync(display, False);
}

static void launch_and_measure_on(const gchar *display_name,
				  const gchar *config_content,
				  const gchar *dpi,
			       TestWindowBox *main_box, TestWindowBox *eq_box,
			       TestWindowBox *playlist_box, GPid *child_out,
			       Display **display_out, Window *main_out,
			       Window *eq_out, Window *playlist_out,
			       gchar **runtime_dir_out)
{
	gchar *runtime_directory;
	gchar *resource_backup;
	gchar *resource_dpi;
	gchar **environment;
	const gchar *arguments[] = { (const gchar *) XMMS_BINARY, NULL };
	GError *error = NULL;
	GPid child = 0;
	Display *display;
	Window main_window, eq_window, playlist_window;

	runtime_directory = g_dir_make_tmp("xmms-dock-resnap-XXXXXX", &error);
	g_assert_no_error(error);
	g_assert_nonnull(runtime_directory);
	test_write_config(runtime_directory, config_content);

	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	resource_backup = test_read_resource_manager(display);
	resource_dpi = dpi ? g_strdup_printf("Xft.dpi: %s\n", dpi) : NULL;
	test_write_resource_manager(display, resource_dpi);

	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", runtime_directory,
				       TRUE);
	environment = g_environ_setenv(environment, "TMPDIR", runtime_directory,
				       TRUE);
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11",
				       TRUE);
	if (display_name)
		environment = g_environ_setenv(environment, "DISPLAY",
					       display_name, TRUE);
	test_spawn_with_env(arguments, environment, NULL, NULL, &child);
	g_strfreev(environment);

	main_window = wait_for_window(display, "XMMS");
	eq_window = wait_for_window(display, "XMMS Equalizer");
	playlist_window = wait_for_window(display, "XMMS Playlist");
	wait_for_settled_layout(display, main_window, eq_window,
				playlist_window, main_box, eq_box,
				playlist_box);

	test_write_resource_manager(display, resource_backup);
	g_free(resource_backup);
	g_free(resource_dpi);

	*child_out = child;
	*display_out = display;
	*main_out = main_window;
	*eq_out = eq_window;
	*playlist_out = playlist_window;
	*runtime_dir_out = runtime_directory;
}

static void launch_and_measure(const gchar *config_content, const gchar *dpi,
			       TestWindowBox *main_box, TestWindowBox *eq_box,
			       TestWindowBox *playlist_box, GPid *child_out,
			       Display **display_out, Window *main_out,
			       Window *eq_out, Window *playlist_out,
			       gchar **runtime_dir_out)
{
	launch_and_measure_on(NULL, config_content, dpi, main_box, eq_box,
			      playlist_box, child_out, display_out, main_out,
			      eq_out, playlist_out, runtime_dir_out);
}

static void drag_playlist_resize_grip(Display *display, Window playlist_window)
{
	Window root = DefaultRootWindow(display);
	Window child_return;
	gint screen = DefaultScreen(display);
	gint win_x, win_y, root_x, root_y;
	guint win_w = 0, win_h = 0, border, depth;

	XGetGeometry(display, playlist_window, &root, &win_x, &win_y,
		     &win_w, &win_h, &border, &depth);
	XTranslateCoordinates(display, playlist_window, root, 0, 0,
			      &win_x, &win_y, &child_return);

	XTestFakeMotionEvent(display, screen, win_x + (gint) win_w - 12,
			     win_y + (gint) win_h - 12, CurrentTime);
	XTestFakeButtonEvent(display, Button1, True, CurrentTime);
	XTestFakeMotionEvent(display, screen, win_x + (gint) win_w + 138,
			     win_y + (gint) win_h + 75, CurrentTime);
	g_usleep(300000);
	XTestFakeButtonEvent(display, Button1, False, CurrentTime);
	g_usleep(200000);
}

static void finish_child(GPid child, Display *display,
			 gchar *runtime_directory)
{
	terminate_child(child);
	XCloseDisplay(display);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
}

static void assert_flush_doubled_stack(const TestWindowBox *main_box,
				       const TestWindowBox *eq_box,
				       const TestWindowBox *playlist_box)
{
	g_assert_cmpint(main_box->x, ==, 20);
	g_assert_cmpint(main_box->y, ==, 20);
	g_assert_cmpint(main_box->width, ==, 550);
	g_assert_cmpint(main_box->height, ==, 232);
	g_assert_cmpint(eq_box->x, ==, 20);
	g_assert_cmpint(eq_box->y, ==, main_box->y + main_box->height);
	g_assert_cmpint(eq_box->width, ==, 550);
	g_assert_cmpint(eq_box->height, ==, 232);
	g_assert_cmpint(playlist_box->x, ==, 20);
	g_assert_cmpint(playlist_box->y,
			==, eq_box->y + eq_box->height);
	g_assert_cmpint(playlist_box->width, ==, 600);
	g_assert_cmpint(playlist_box->height, ==, 464);
}

static void assert_flush_single_stack(const TestWindowBox *main_box,
				      const TestWindowBox *eq_box,
				      const TestWindowBox *playlist_box)
{
	g_assert_cmpint(main_box->x, ==, 20);
	g_assert_cmpint(main_box->y, ==, 20);
	g_assert_cmpint(main_box->width, ==, 275);
	g_assert_cmpint(main_box->height, ==, 116);
	g_assert_cmpint(eq_box->x, ==, 20);
	g_assert_cmpint(eq_box->y, ==, main_box->y + main_box->height);
	g_assert_cmpint(eq_box->width, ==, 275);
	g_assert_cmpint(eq_box->height, ==, 116);
	g_assert_cmpint(playlist_box->x, ==, 20);
	g_assert_cmpint(playlist_box->y,
			==, eq_box->y + eq_box->height);
	g_assert_cmpint(playlist_box->width, ==, 300);
	g_assert_cmpint(playlist_box->height, ==, 232);
}

static void assert_flush_triple_stack(const TestWindowBox *main_box,
				       const TestWindowBox *eq_box,
				       const TestWindowBox *playlist_box)
{
	g_assert_cmpint(main_box->x, ==, 20);
	g_assert_cmpint(main_box->y, ==, 20);
	g_assert_cmpint(main_box->width, ==, 825);
	g_assert_cmpint(main_box->height, ==, 348);
	g_assert_cmpint(eq_box->x, ==, 20);
	g_assert_cmpint(eq_box->y, ==, main_box->y + main_box->height);
	g_assert_cmpint(eq_box->width, ==, 825);
	g_assert_cmpint(eq_box->height, ==, 348);
	g_assert_cmpint(playlist_box->x, ==, 20);
	g_assert_cmpint(playlist_box->y,
			==, eq_box->y + eq_box->height);
	g_assert_cmpint(playlist_box->width, ==, 900);
	g_assert_cmpint(playlist_box->height, ==, 696);
}

static void assert_default_enlarged_stack(const TestWindowBox *main_box,
					  const TestWindowBox *eq_box,
					  const TestWindowBox *playlist_box,
					  gint scale)
{
	g_assert_cmpint(main_box->x, !=, 20);
	g_assert_cmpint(main_box->width, ==, 275 * scale);
	g_assert_cmpint(main_box->height, ==, 116 * scale);
	g_assert_cmpint(eq_box->x, ==, main_box->x);
	g_assert_cmpint(eq_box->y, ==, main_box->y + main_box->height);
	g_assert_cmpint(eq_box->width, ==, 275 * scale);
	g_assert_cmpint(eq_box->height, ==, 116 * scale);
	g_assert_cmpint(playlist_box->x, ==, main_box->x);
	g_assert_cmpint(playlist_box->y, ==, eq_box->y + eq_box->height);
	g_assert_cmpint(playlist_box->width, ==, 550 * scale);
	g_assert_cmpint(playlist_box->height, ==, 232 * scale);
}

static void test_autoscaled_start_is_flush(void)
{
	TestWindowBox main_box, eq_box, playlist_box;
	GPid child;
	Display *display;
	Window main_window, eq_window, playlist_window;
	gchar *runtime_directory;

	launch_and_measure(VERTICAL_CHAIN_CONFIG, "192", &main_box, &eq_box,
			   &playlist_box, &child, &display, &main_window,
			   &eq_window, &playlist_window, &runtime_directory);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	assert_flush_doubled_stack(&main_box, &eq_box, &playlist_box);
	finish_child(child, display, runtime_directory);
}

static void test_enlarge_toggle_from_single_baseline_stays_flush(void)
{
	TestWindowBox main_box, eq_box, playlist_box;
	GPid child;
	Display *display;
	Window main_window, eq_window, playlist_window;
	gchar *runtime_directory;

	launch_and_measure(SINGLE_CHAIN_CONFIG, NULL, &main_box, &eq_box,
			   &playlist_box, &child, &display, &main_window,
			   &eq_window, &playlist_window, &runtime_directory);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	assert_flush_single_stack(&main_box, &eq_box, &playlist_box);

	send_ctrl_d(display, main_window);
	wait_for_settled_layout(display, main_window, eq_window,
				playlist_window, &main_box, &eq_box,
				&playlist_box);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	assert_default_enlarged_stack(&main_box, &eq_box, &playlist_box, 2);

	send_ctrl_d(display, main_window);
	wait_for_settled_layout(display, main_window, eq_window,
				playlist_window, &main_box, &eq_box,
				&playlist_box);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	assert_flush_single_stack(&main_box, &eq_box, &playlist_box);

	finish_child(child, display, runtime_directory);
}

static void test_enlarge_toggle_from_double_baseline_stays_flush(void)
{
	TestWindowBox main_box, eq_box, playlist_box;
	GPid child, xvfb_pid = 0;
	Display *display;
	Window main_window, eq_window, playlist_window;
	gchar *runtime_directory, *display_name = NULL;

	if (!test_start_xvfb("2560x1440x24", &xvfb_pid, &display_name))
	{
		g_test_skip("Xvfb is not available");
		return;
	}
	launch_and_measure_on(display_name, VERTICAL_CHAIN_CONFIG, "192",
			      &main_box, &eq_box, &playlist_box, &child,
			      &display, &main_window, &eq_window,
			      &playlist_window, &runtime_directory);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	assert_flush_doubled_stack(&main_box, &eq_box, &playlist_box);

	send_ctrl_d(display, main_window);
	wait_for_settled_layout(display, main_window, eq_window,
				playlist_window, &main_box, &eq_box,
				&playlist_box);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	assert_default_enlarged_stack(&main_box, &eq_box, &playlist_box, 3);

	send_ctrl_d(display, main_window);
	wait_for_settled_layout(display, main_window, eq_window,
				playlist_window, &main_box, &eq_box,
				&playlist_box);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	assert_flush_doubled_stack(&main_box, &eq_box, &playlist_box);

	finish_child(child, display, runtime_directory);
	terminate_child(xvfb_pid);
	g_free(display_name);
}

static void test_triple_start_and_toggle_stay_flush(void)
{
	TestWindowBox main_box, eq_box, playlist_box;
	GPid child, xvfb_pid = 0;
	Display *display;
	Window main_window, eq_window, playlist_window;
	gchar *runtime_directory, *display_name = NULL;

	if (!test_start_xvfb("2560x1440x24", &xvfb_pid, &display_name))
	{
		g_test_skip("Xvfb is not available");
		return;
	}
	launch_and_measure_on(display_name, TRIPLE_CHAIN_CONFIG, NULL,
			      &main_box, &eq_box, &playlist_box, &child,
			      &display, &main_window, &eq_window,
			      &playlist_window, &runtime_directory);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	assert_flush_triple_stack(&main_box, &eq_box, &playlist_box);

	send_ctrl_d(display, main_window);
	wait_for_settled_layout(display, main_window, eq_window,
				playlist_window, &main_box, &eq_box,
				&playlist_box);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	assert_flush_triple_stack(&main_box, &eq_box, &playlist_box);

	send_ctrl_d(display, main_window);
	wait_for_settled_layout(display, main_window, eq_window,
				playlist_window, &main_box, &eq_box,
				&playlist_box);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	assert_flush_triple_stack(&main_box, &eq_box, &playlist_box);

	finish_child(child, display, runtime_directory);
	terminate_child(xvfb_pid);
	g_free(display_name);
}

static void test_playlist_drag_resize_stays_flush_at_triple_scale(void)
{
	TestWindowBox main_box, eq_box, playlist_box;
	GPid child, xvfb_pid = 0;
	Display *display;
	Window main_window, eq_window, playlist_window;
	gchar *runtime_directory, *display_name = NULL;

	if (!test_start_xvfb("2560x1600x24", &xvfb_pid, &display_name))
	{
		g_test_skip("Xvfb is not available");
		return;
	}
	launch_and_measure_on(display_name, TRIPLE_CHAIN_CONFIG, NULL,
			      &main_box, &eq_box, &playlist_box, &child,
			      &display, &main_window, &eq_window,
			      &playlist_window, &runtime_directory);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	assert_flush_triple_stack(&main_box, &eq_box, &playlist_box);

	drag_playlist_resize_grip(display, playlist_window);
	wait_for_settled_layout(display, main_window, eq_window,
				playlist_window, &main_box, &eq_box,
				&playlist_box);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_cmpint(playlist_box.width, ==, 1050);
	g_assert_cmpint(playlist_box.height, ==, 783);
	g_assert_cmpint(playlist_box.x, ==, 20);
	g_assert_cmpint(playlist_box.y, ==, eq_box.y + eq_box.height);
	g_assert_cmpint(main_box.width, ==, 825);
	g_assert_cmpint(main_box.height, ==, 348);

	finish_child(child, display, runtime_directory);
	terminate_child(xvfb_pid);
	g_free(display_name);
}

int main(int argc, char **argv)
{
	GPid xvfb_pid = 0;
	gchar *xvfb_display = NULL;
	int result;

	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/dock-resnap/autoscaled-start-is-flush",
			test_autoscaled_start_is_flush);
	g_test_add_func("/dock-resnap/enlarge-toggle-from-single-baseline",
			test_enlarge_toggle_from_single_baseline_stays_flush);
	g_test_add_func("/dock-resnap/enlarge-toggle-from-double-baseline",
			test_enlarge_toggle_from_double_baseline_stays_flush);
	g_test_add_func("/dock-resnap/triple-start-and-toggle-stay-flush",
			test_triple_start_and_toggle_stay_flush);
	g_test_add_func("/dock-resnap/playlist-drag-resize-at-triple-scale",
			test_playlist_drag_resize_stays_flush_at_triple_scale);

	if (!test_start_xvfb("1280x1024x24", &xvfb_pid, &xvfb_display))
	{
		g_print("Xvfb is not available; skipping the e2e suite\n");
		return 0;
	}
	g_setenv("DISPLAY", xvfb_display, TRUE);

	result = g_test_run();

	terminate_child(xvfb_pid);
	g_free(xvfb_display);
	return result;
}
