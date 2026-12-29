#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>
#include <glib.h>

#include "test-spawn-common.h"
#include "test-x11-capture.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

#define SUITE_WAIT_ATTEMPTS 100
#define SUITE_WAIT_DELAY_US 20000
#define WHEEL_SETTLE_ATTEMPTS 30
#define PLAYLIST_ENTRIES 40
#define PLAYLIST_LIST_Y 20

#define WHEEL_CONFIG \
	"[xmms]\n" \
	"player_x=20\n" \
	"player_y=20\n" \
	"playlist_x=20\n" \
	"playlist_y=252\n" \
	"playlist_width=300\n" \
	"playlist_height=232\n" \
	"playlist_visible=TRUE\n" \
	"equalizer_visible=FALSE\n" \
	"skin_autoscale=FALSE\n"

#define WHEEL_CONFIG_DOUBLESIZE \
	"[xmms]\n" \
	"player_x=20\n" \
	"player_y=20\n" \
	"playlist_x=20\n" \
	"playlist_y=252\n" \
	"playlist_width=300\n" \
	"playlist_height=232\n" \
	"playlist_visible=TRUE\n" \
	"equalizer_visible=FALSE\n" \
	"skin_autoscale=FALSE\n" \
	"doublesize=TRUE\n"

#define WHEEL_CONFIG_EXPLICIT_FONT_SCALE \
	WHEEL_CONFIG_DOUBLESIZE \
	"playlist_font_scale=100\n"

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

static void launch_on(const gchar *display_name, const gchar *config,
		      Window *playlist_out, GPid *child_out,
		      Display **display_out, gchar **runtime_dir_out)
{
	gchar *runtime_directory;
	gchar **environment;
	const gchar *arguments[] = { (const gchar *) XMMS_BINARY, NULL };
	GError *error = NULL;
	GPid child = 0;
	Display *display;
	Window playlist_window;

	runtime_directory = g_dir_make_tmp("xmms-playlist-wheel-XXXXXX",
					   &error);
	g_assert_no_error(error);
	g_assert_nonnull(runtime_directory);
	test_write_config(runtime_directory, config);
	test_write_playlist(runtime_directory, PLAYLIST_ENTRIES);

	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);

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

	playlist_window = wait_for_window(display, "XMMS Playlist");
	g_assert_cmpuint(playlist_window, !=, None);
	g_usleep(500000);

	*playlist_out = playlist_window;
	*child_out = child;
	*display_out = display;
	*runtime_dir_out = runtime_directory;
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

static void send_wheel_notch(Display *display, Window window, guint button)
{
	XWindowAttributes attributes;
	gboolean ok;

	ok = XGetWindowAttributes(display, window, &attributes);
	g_assert_true(ok);
	XTestFakeMotionEvent(display, -1, attributes.x + attributes.width / 2,
			     attributes.y + attributes.height / 2,
			     CurrentTime);
	XTestFakeButtonEvent(display, button, True, CurrentTime);
	XTestFakeButtonEvent(display, button, False, CurrentTime);
	XFlush(display);
}

static gint measure_text_row_pitch(Display *display, Window window,
				   gint scale)
{
	XImage *image = test_grab_window(display, window);
	gint list_x = 12 * scale, list_y = 20 * scale;
	gint x_end = list_x + 120 * scale;
	gint y_end = list_y + 140 * scale;
	glong *brightness;
	glong max_bright = 0, threshold;
	gint width = image->width, height = image->height;
	gint first_band = -1, second_band = -1;
	gint in_band = 0, sub_threshold = 0;
	gint y, x, pitch;

	if (x_end >= width)
		x_end = width - 1;
	if (y_end >= height)
		y_end = height - 1;

	brightness = g_new0(glong, height);
	for (y = list_y; y < y_end; y++)
		for (x = list_x; x < x_end; x++)
		{
			gulong pixel = XGetPixel(image, x, y);
			glong bright = (pixel & 0xff) +
				       ((pixel >> 8) & 0xff) +
				       ((pixel >> 16) & 0xff);

			if (bright > brightness[y])
				brightness[y] = bright;
			if (brightness[y] > max_bright)
				max_bright = brightness[y];
		}
	XDestroyImage(image);

	threshold = max_bright * 2 / 5;
	for (y = list_y; y < y_end && second_band == -1; y++)
	{
		if (brightness[y] >= threshold)
		{
			if (!in_band)
			{
				if (first_band == -1)
					first_band = y;
				else
					second_band = y;
				in_band = 1;
			}
			sub_threshold = 0;
		}
		else if (in_band && ++sub_threshold >= 3)
			in_band = 0;
	}
	g_free(brightness);

	if (first_band == -1 || second_band == -1)
		return -1;
	pitch = second_band - first_band;
	return pitch;
}

static void region_assert(XImage *a, XImage *b, glong expected_diffs)
{
	glong differing = test_count_region_pixel_diffs(a, b, PLAYLIST_LIST_Y);

	g_test_message("list-area differing pixels: %ld (expected %s 0)",
		       differing, expected_diffs == 0 ? "" : ">");
	if (expected_diffs == 0)
		g_assert_cmpint(differing, ==, 0);
	else
		g_assert_cmpint(differing, >, 0);
}

static void test_playlist_wheel_scrolls_list(void)
{
	GPid xvfb_pid = 0, child;
	gchar *display_name = NULL, *runtime_directory = NULL;
	Display *display;
	Window playlist_window;
	XImage *baseline, *after_down, *after_up;

	if (!test_start_xvfb("1280x1024x24", &xvfb_pid, &display_name))
	{
		g_test_skip("Xvfb is not available");
		return;
	}

	launch_on(display_name, WHEEL_CONFIG, &playlist_window, &child,
		  &display, &runtime_directory);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);

	test_wait_for_stable_region(display, playlist_window, PLAYLIST_LIST_Y,
				    WHEEL_SETTLE_ATTEMPTS, &baseline);

	send_wheel_notch(display, playlist_window, Button5);
	test_wait_for_stable_region(display, playlist_window, PLAYLIST_LIST_Y,
				    WHEEL_SETTLE_ATTEMPTS, &after_down);
	region_assert(baseline, after_down, 1);

	send_wheel_notch(display, playlist_window, Button4);
	test_wait_for_stable_region(display, playlist_window, PLAYLIST_LIST_Y,
				    WHEEL_SETTLE_ATTEMPTS, &after_up);
	region_assert(after_down, after_up, 1);
	region_assert(baseline, after_up, 0);

	XDestroyImage(baseline);
	XDestroyImage(after_down);
	XDestroyImage(after_up);

	terminate_child(child);
	XCloseDisplay(display);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
	terminate_child(xvfb_pid);
	g_free(display_name);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
}

static void test_playlist_text_scales_with_skin(void)
{
	GPid xvfb_pid = 0, child;
	gchar *display_name = NULL, *runtime_directory = NULL;
	Display *display;
	Window playlist_window;
	XImage *settled;
	gint pitch_single, pitch_double;

	if (!test_start_xvfb("1280x1024x24", &xvfb_pid, &display_name))
	{
		g_test_skip("Xvfb is not available");
		return;
	}

	launch_on(display_name, WHEEL_CONFIG, &playlist_window, &child,
		  &display, &runtime_directory);
	test_wait_for_stable_region(display, playlist_window, PLAYLIST_LIST_Y,
				    WHEEL_SETTLE_ATTEMPTS, &settled);
	XDestroyImage(settled);
	pitch_single = measure_text_row_pitch(display, playlist_window, 1);
	terminate_child(child);
	XCloseDisplay(display);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);

	launch_on(display_name, WHEEL_CONFIG_DOUBLESIZE, &playlist_window,
		  &child, &display, &runtime_directory);
	test_wait_for_stable_region(display, playlist_window, PLAYLIST_LIST_Y,
				    WHEEL_SETTLE_ATTEMPTS, &settled);
	XDestroyImage(settled);
	pitch_double = measure_text_row_pitch(display, playlist_window, 2);
	terminate_child(child);
	XCloseDisplay(display);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
	terminate_child(xvfb_pid);
	g_free(display_name);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);

	g_test_message("playlist row pitch: 1x=%dpx, 2x=%dpx",
		       pitch_single, pitch_double);
	g_assert_cmpint(pitch_single, >=, 10);
	g_assert_cmpint(pitch_single, <=, 16);
	g_assert_cmpint(pitch_double, >=, 22);
	g_assert_cmpint(pitch_double, <=, 30);
	g_assert_cmpint(pitch_double * 5, >=, pitch_single * 8);
}

static void test_playlist_honours_explicit_font_scale(void)
{
	GPid xvfb_pid = 0, child;
	gchar *display_name = NULL, *runtime_directory = NULL;
	Display *display;
	Window playlist_window;
	XImage *settled;
	gint pitch;

	if (!test_start_xvfb("1280x1024x24", &xvfb_pid, &display_name))
	{
		g_test_skip("Xvfb is not available");
		return;
	}

	launch_on(display_name, WHEEL_CONFIG_EXPLICIT_FONT_SCALE,
		  &playlist_window, &child, &display, &runtime_directory);
	test_wait_for_stable_region(display, playlist_window, PLAYLIST_LIST_Y,
				    WHEEL_SETTLE_ATTEMPTS, &settled);
	XDestroyImage(settled);
	pitch = measure_text_row_pitch(display, playlist_window, 2);
	terminate_child(child);
	XCloseDisplay(display);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
	terminate_child(xvfb_pid);
	g_free(display_name);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);

	g_test_message("explicit playlist_font_scale row pitch: %dpx",
		       pitch);
	g_assert_cmpint(pitch, >=, 38);
	g_assert_cmpint(pitch, <=, 46);
}

static void assert_toggle_pitch(const gchar *config, gint expect_pitch_low,
				gint expect_pitch_high)
{
	GPid xvfb_pid = 0, child;
	gchar *display_name = NULL, *runtime_directory = NULL;
	Display *display;
	Window main_window, playlist_window;
	XImage *settled;
	guint width = 0, height = 0;
	gint pitch_single, pitch_double;

	if (!test_start_xvfb("1280x1024x24", &xvfb_pid, &display_name))
	{
		g_test_skip("Xvfb is not available");
		return;
	}
	launch_on(display_name, config, &playlist_window, &child,
		  &display, &runtime_directory);
	main_window = test_wait_for_window(display, "XMMS");
	g_assert_cmpuint(main_window, !=, None);
	test_wait_for_stable_region(display, playlist_window, PLAYLIST_LIST_Y,
				    WHEEL_SETTLE_ATTEMPTS, &settled);
	XDestroyImage(settled);
	pitch_single = measure_text_row_pitch(display, playlist_window, 1);

	send_ctrl_d(display, main_window);
	g_assert_true(test_wait_for_window_geometry(display, playlist_window,
						    1100, 464, &width, &height,
						    SUITE_WAIT_ATTEMPTS));
	test_wait_for_stable_region(display, playlist_window, PLAYLIST_LIST_Y,
				    WHEEL_SETTLE_ATTEMPTS, &settled);
	XDestroyImage(settled);
	pitch_double = measure_text_row_pitch(display, playlist_window, 2);

	terminate_child(child);
	XCloseDisplay(display);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
	terminate_child(xvfb_pid);
	g_free(display_name);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);

	g_test_message("runtime toggle row pitch: 1x=%dpx, 2x=%dpx",
		       pitch_single, pitch_double);
	g_assert_cmpint(pitch_single, >=, 10);
	g_assert_cmpint(pitch_single, <=, 16);
	g_assert_cmpint(pitch_double, >=, expect_pitch_low);
	g_assert_cmpint(pitch_double, <=, expect_pitch_high);
}

static void test_playlist_text_follows_runtime_scale(void)
{
	assert_toggle_pitch(WHEEL_CONFIG, 22, 30);
}

static void test_playlist_saved_default_font_stays_auto(void)
{
	assert_toggle_pitch(WHEEL_CONFIG
			    "playlist_font_scale=100\n"
			    "window_scale=1\n", 22, 30);
}

static void test_playlist_explicit_font_survives_runtime_scale(void)
{
	assert_toggle_pitch(WHEEL_CONFIG
			    "playlist_font_scale=100\n", 38, 46);
}

int main(int argc, char **argv)
{
	GPid xvfb_pid = 0;
	gchar *xvfb_display = NULL;
	int result;

	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/playlist-wheel/scrolls-list-and-restores",
			test_playlist_wheel_scrolls_list);
	g_test_add_func("/playlist-wheel/text-follows-skin-scale",
			test_playlist_text_scales_with_skin);
	g_test_add_func("/playlist-wheel/honours-explicit-font-scale",
			test_playlist_honours_explicit_font_scale);
	g_test_add_func("/playlist-wheel/text-follows-runtime-scale",
			test_playlist_text_follows_runtime_scale);
	g_test_add_func("/playlist-wheel/saved-default-font-stays-auto",
			test_playlist_saved_default_font_stays_auto);
	g_test_add_func("/playlist-wheel/explicit-font-survives-runtime-scale",
			test_playlist_explicit_font_survives_runtime_scale);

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
