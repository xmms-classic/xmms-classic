#include <X11/Xlib.h>
#include <X11/Xatom.h>
#include <X11/extensions/XTest.h>
#include <glib.h>
#include <string.h>

#include "test-spawn-common.h"
#include "test-x11-capture.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

#define SUITE_WAIT_ATTEMPTS 100
#define SUITE_WAIT_DELAY_US 20000

#define SINGLE_SIZE_WIDTH 275
#define SINGLE_SIZE_HEIGHT 116
#define DOUBLE_SIZE_WIDTH 550
#define DOUBLE_SIZE_HEIGHT 232
#define TRIPLE_SIZE_WIDTH 825
#define TRIPLE_SIZE_HEIGHT 348
#define FIRST_RUN_PLAYLIST_HEIGHT 232

static const gchar *launch_gdk_scale;

static void write_config(const gchar *home, const gchar *extra)
{
	gchar *content = g_strdup_printf("[xmms]\n"
					 "playlist_visible=FALSE\n"
					 "equalizer_visible=FALSE\n"
					 "%s", extra ? extra : "");

	test_write_config(home, content);
	g_free(content);
}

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

static gint expected_startup_scale(const gchar *dpi)
{
	Display *display = XOpenDisplay(NULL);
	gdouble coefficient;

	g_assert_nonnull(display);
	coefficient = MIN(DisplayWidth(display, DefaultScreen(display)) / 2560.0,
			  DisplayHeight(display, DefaultScreen(display)) / 1440.0);
	if (dpi)
		coefficient = MAX(coefficient,
				  g_ascii_strtod(dpi, NULL) / 96.0);
	XCloseDisplay(display);
	return CLAMP((gint) (coefficient + 0.5), 1, 3);
}

static void launch_and_measure_on(const gchar *display_name,
				  gboolean create_config,
				  const gchar *config_extra,
				  const gchar *dpi, guint *width,
				  guint *height, gchar **config_contents,
				  GPid *child_out, Display **display_out,
				  Window *main_out, gchar **runtime_dir_out)
{
	gchar *runtime_directory;
	gchar *resource_backup;
	gchar *resource_dpi;
	gchar **environment;
	const gchar *arguments[] = { (const gchar *) XMMS_BINARY, NULL };
	GError *error = NULL;
	GPid child = 0;
	Display *display;
	Window main_window;

	runtime_directory = g_dir_make_tmp("xmms-hidpi-startup-XXXXXX", &error);
	g_assert_no_error(error);
	g_assert_nonnull(runtime_directory);
	if (create_config)
		write_config(runtime_directory, config_extra);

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
	if (launch_gdk_scale)
		environment = g_environ_setenv(environment, "GDK_SCALE",
					       launch_gdk_scale, TRUE);
	if (display_name)
		environment = g_environ_setenv(environment, "DISPLAY",
					       display_name, TRUE);
	test_spawn_with_env(arguments, environment, NULL, NULL, &child);
	g_strfreev(environment);

	main_window = wait_for_window(display, "XMMS");
	if (main_window != None)
		test_wait_for_stable_size(display, main_window, width, height);

	if (config_contents)
	{
		gchar *path = g_build_filename(runtime_directory, ".xmms",
					       "config", NULL);
		gboolean read_config = g_file_get_contents(path,
							   config_contents,
							   NULL, NULL);

		g_assert_true(read_config);
		g_free(path);
	}

	test_write_resource_manager(display, resource_backup);
	g_free(resource_backup);
	g_free(resource_dpi);

	if (child_out)
	{
		*child_out = child;
		*display_out = display;
		*main_out = main_window;
		*runtime_dir_out = runtime_directory;
		return;
	}

	terminate_child(child);
	XCloseDisplay(display);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
}

static void finish_launch(GPid child, Display *display,
			  gchar *runtime_directory)
{
	terminate_child(child);
	XCloseDisplay(display);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
}

static void launch_and_measure(const gchar *config_extra, const gchar *dpi,
			       guint *width, guint *height)
{
	launch_and_measure_on(NULL, TRUE, config_extra, dpi, width, height,
			      NULL, NULL, NULL, NULL, NULL);
}

static void assert_measured(const gchar *config_extra, const gchar *dpi,
			    guint expect_width, guint expect_height)
{
	guint width = 0, height = 0;

	launch_and_measure(config_extra, dpi, &width, &height);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_cmpuint(width, ==, expect_width);
	g_assert_cmpuint(height, ==, expect_height);
}

static void test_dpi_192_starts_doublesize(void)
{
	assert_measured(NULL, "192", DOUBLE_SIZE_WIDTH, DOUBLE_SIZE_HEIGHT);
}

static void test_dpi_96_matches_scale_rule(void)
{
	gint expected = expected_startup_scale("96");

	assert_measured(NULL, "96", (guint) expected * SINGLE_SIZE_WIDTH,
			(guint) expected * SINGLE_SIZE_HEIGHT);
}

static void test_dpi_unset_matches_scale_rule(void)
{
	gint expected = expected_startup_scale(NULL);

	assert_measured(NULL, NULL, (guint) expected * SINGLE_SIZE_WIDTH,
			(guint) expected * SINGLE_SIZE_HEIGHT);
}

static void test_autoscale_opt_out_starts_single_size(void)
{
	assert_measured("skin_autoscale=FALSE\n", "192",
			SINGLE_SIZE_WIDTH, SINGLE_SIZE_HEIGHT);
}

static void test_skin_scale_override_pins_single_size(void)
{
	assert_measured("skin_scale=1.0\n", "192",
			SINGLE_SIZE_WIDTH, SINGLE_SIZE_HEIGHT);
}

static void test_skin_scale_override_forces_doublesize(void)
{
	assert_measured("skin_scale=1.5\n", NULL,
			DOUBLE_SIZE_WIDTH, DOUBLE_SIZE_HEIGHT);
}

static void test_skin_scale_override_triple_size(void)
{
	assert_measured("skin_scale=3.0\n", NULL,
			TRIPLE_SIZE_WIDTH, TRIPLE_SIZE_HEIGHT);
}

static void run_on_private_screen(const gchar *geometry, guint *width,
				  guint *height)
{
	GPid xvfb_pid = 0;
	gchar *display_name = NULL;

	if (!test_start_xvfb(geometry, &xvfb_pid, &display_name))
	{
		g_test_skip("Xvfb is not available");
		return;
	}
	launch_and_measure_on(display_name, TRUE, NULL, NULL, width, height,
			      NULL, NULL, NULL, NULL, NULL);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	terminate_child(xvfb_pid);
	g_free(display_name);
}

static void test_resolution_4k_starts_doublesize(void)
{
	guint width = 0, height = 0;

	run_on_private_screen("3840x2160x24", &width, &height);
	if (width == 0)
		return;
	g_assert_cmpuint(width, ==, DOUBLE_SIZE_WIDTH);
	g_assert_cmpuint(height, ==, DOUBLE_SIZE_HEIGHT);
}

static void test_resolution_qhd_starts_single_size(void)
{
	guint width = 0, height = 0;

	run_on_private_screen("2560x1440x24", &width, &height);
	if (width == 0)
		return;
	g_assert_cmpuint(width, ==, SINGLE_SIZE_WIDTH);
	g_assert_cmpuint(height, ==, SINGLE_SIZE_HEIGHT);
}

static void test_resolution_8k_starts_triple_size(void)
{
	guint width = 0, height = 0;

	run_on_private_screen("7680x4320x24", &width, &height);
	if (width == 0)
		return;
	g_assert_cmpuint(width, ==, TRIPLE_SIZE_WIDTH);
	g_assert_cmpuint(height, ==, TRIPLE_SIZE_HEIGHT);
}

static void test_skin_scale_override_wins_over_persisted_doublesize(void)
{
	assert_measured("skin_scale=1.0\n"
			"doublesize=TRUE\n", NULL,
			SINGLE_SIZE_WIDTH, SINGLE_SIZE_HEIGHT);
}

static void test_autoscale_clears_persisted_doublesize(void)
{
	assert_measured("doublesize=TRUE\n", "96",
			SINGLE_SIZE_WIDTH, SINGLE_SIZE_HEIGHT);
	assert_measured("doublesize=TRUE\n", "192",
			DOUBLE_SIZE_WIDTH, DOUBLE_SIZE_HEIGHT);
}

static void test_legacy_opt_out_doublesize_is_baseline(void)
{
	assert_measured("skin_autoscale=FALSE\n"
			"doublesize=TRUE\n", "192",
			DOUBLE_SIZE_WIDTH, DOUBLE_SIZE_HEIGHT);
}

static void test_skin_enlarge_adds_one_step(void)
{
	assert_measured("skin_scale=1.0\n"
			"skin_enlarge=TRUE\n", NULL,
			DOUBLE_SIZE_WIDTH, DOUBLE_SIZE_HEIGHT);
	assert_measured("skin_scale=1.5\n"
			"skin_enlarge=TRUE\n", NULL,
			TRIPLE_SIZE_WIDTH, TRIPLE_SIZE_HEIGHT);
	assert_measured("skin_enlarge=TRUE\n", "192",
			TRIPLE_SIZE_WIDTH, TRIPLE_SIZE_HEIGHT);
}

static void test_skin_enlarge_caps_at_triple_size(void)
{
	assert_measured("skin_scale=3.0\n"
			"skin_enlarge=TRUE\n", NULL,
			TRIPLE_SIZE_WIDTH, TRIPLE_SIZE_HEIGHT);
}

static void test_first_run_uses_autoscale_baseline(void)
{
	guint width = 0, height = 0;
	gchar *config_contents = NULL;
	const gchar *scale;
	gdouble seeded_scale;
	Window eq_window, playlist_window;
	TestWindowBox main_box, eq_box, playlist_box;
	gint screen_w, screen_h, group_w, group_h, expect_x, expect_y;
	GPid child;
	Display *display;
	Window main_window;
	gchar *runtime_directory = NULL;

	launch_and_measure_on(NULL, FALSE, NULL, NULL, &width, &height,
			      &config_contents, &child, &display,
			      &main_window, &runtime_directory);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_cmpuint(width, ==, SINGLE_SIZE_WIDTH);
	g_assert_cmpuint(height, ==, SINGLE_SIZE_HEIGHT);

	g_assert_nonnull(config_contents);
	g_assert_nonnull(strstr(config_contents, "doublesize=FALSE"));
	g_assert_nonnull(strstr(config_contents, "skin_autoscale=TRUE"));
	g_assert_nonnull(strstr(config_contents, "skin_enlarge=FALSE"));
	scale = strstr(config_contents, "skin_scale=");
	g_assert_nonnull(scale);
	seeded_scale = g_ascii_strtod(scale + strlen("skin_scale="), NULL);
	g_assert_cmpfloat(seeded_scale, ==, 0.0);
	g_free(config_contents);

	eq_window = wait_for_window(display, "XMMS Equalizer");
	playlist_window = wait_for_window(display, "XMMS Playlist");
	g_assert_cmpuint(eq_window, !=, None);
	g_assert_cmpuint(playlist_window, !=, None);
	test_wait_for_geometry(display, main_window, &main_box);
	test_wait_for_geometry(display, eq_window, &eq_box);
	test_wait_for_geometry(display, playlist_window, &playlist_box);

	g_assert_cmpint(eq_box.y, ==, main_box.y);
	g_assert_cmpint(eq_box.x, ==, main_box.x + (gint) main_box.width);
	g_assert_cmpuint(eq_box.width, ==, SINGLE_SIZE_WIDTH);
	g_assert_cmpuint(eq_box.height, ==, SINGLE_SIZE_HEIGHT);

	g_assert_cmpint(playlist_box.x, ==, main_box.x);
	g_assert_cmpint(playlist_box.y, ==, main_box.y + (gint) main_box.height);
	g_assert_cmpuint(playlist_box.width, ==, 2 * SINGLE_SIZE_WIDTH);
	g_assert_cmpuint(playlist_box.height, ==, FIRST_RUN_PLAYLIST_HEIGHT);

	screen_w = DisplayWidth(display, DefaultScreen(display));
	screen_h = DisplayHeight(display, DefaultScreen(display));
	group_w = 2 * SINGLE_SIZE_WIDTH;
	group_h = SINGLE_SIZE_HEIGHT + FIRST_RUN_PLAYLIST_HEIGHT;
	expect_x = (screen_w - group_w) / 2;
	expect_y = (screen_h - group_h) / 2;
	if (expect_x < 0)
		expect_x = 0;
	if (expect_y < 0)
		expect_y = 0;
	g_assert_cmpint(main_box.x, ==, expect_x);
	g_assert_cmpint(main_box.y, ==, expect_y);

	finish_launch(child, display, runtime_directory);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
}

static void test_gdk_scale_keeps_documented_device_size(void)
{
	guint width = 0, height = 0;

	launch_gdk_scale = "2";

	launch_and_measure("skin_scale=1.5\n", NULL, &width, &height);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_cmpuint(width, ==, DOUBLE_SIZE_WIDTH);
	g_assert_cmpuint(height, ==, DOUBLE_SIZE_HEIGHT);

	launch_and_measure("skin_scale=2.5\n", NULL, &width, &height);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_cmpuint(width, ==, 824);
	g_assert_cmpuint(height, ==, 348);

	launch_gdk_scale = NULL;
}

static void test_gdk_scale_click_reaches_skin_widgets(void)
{
	guint width = 0, height = 0;
	TestWindowBox box;
	GPid child;
	Display *display;
	Window main_window;
	gchar *runtime_directory = NULL;
	gint layout_scale, x, y;

	launch_gdk_scale = "2";
	launch_and_measure_on(NULL, TRUE, "skin_scale=1.5\n", NULL,
			      &width, &height, NULL, &child, &display,
			      &main_window, &runtime_directory);
	launch_gdk_scale = NULL;

	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_assert_cmpuint(width, ==, DOUBLE_SIZE_WIDTH);
	g_assert_cmpuint(height, ==, DOUBLE_SIZE_HEIGHT);

	g_assert_cmpuint(test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 "XMMS Equalizer"), ==, None);

	test_wait_for_geometry(display, main_window, &box);
	layout_scale = box.width / SINGLE_SIZE_WIDTH;
	x = box.x + 230 * layout_scale;
	y = box.y + 63 * layout_scale;
	g_assert_cmpint(x, >=, 0);
	g_assert_cmpint(y, >=, 0);
	g_assert_cmpint(x, <, DisplayWidth(display, DefaultScreen(display)));
	g_assert_cmpint(y, <, DisplayHeight(display, DefaultScreen(display)));

	XTestFakeMotionEvent(display, -1, x, y, CurrentTime);
	XTestFakeButtonEvent(display, 1, True, CurrentTime);
	XTestFakeButtonEvent(display, 1, False, CurrentTime);
	XFlush(display);

	g_assert_cmpuint(wait_for_window(display, "XMMS Equalizer"), !=,
			 None);

	finish_launch(child, display, runtime_directory);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
}

int main(int argc, char **argv)
{
	GPid xvfb_pid = 0;
	gchar *xvfb_display = NULL;
	int result;

	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/hidpi-startup/dpi-192-starts-doublesize",
			test_dpi_192_starts_doublesize);
	g_test_add_func("/hidpi-startup/dpi-96-matches-scale-rule",
			test_dpi_96_matches_scale_rule);
	g_test_add_func("/hidpi-startup/dpi-unset-matches-scale-rule",
			test_dpi_unset_matches_scale_rule);
	g_test_add_func("/hidpi-startup/opt-out-starts-single-size",
			test_autoscale_opt_out_starts_single_size);
	g_test_add_func("/hidpi-startup/skin-scale-override-pins-single-size",
			test_skin_scale_override_pins_single_size);
	g_test_add_func("/hidpi-startup/skin-scale-override-forces-doublesize",
			test_skin_scale_override_forces_doublesize);
	g_test_add_func("/hidpi-startup/resolution-4k-starts-doublesize",
			test_resolution_4k_starts_doublesize);
	g_test_add_func("/hidpi-startup/resolution-qhd-starts-single-size",
			test_resolution_qhd_starts_single_size);
	g_test_add_func("/hidpi-startup/skin-scale-override-triple-size",
			test_skin_scale_override_triple_size);
	g_test_add_func("/hidpi-startup/resolution-8k-starts-triple-size",
			test_resolution_8k_starts_triple_size);
	g_test_add_func("/hidpi-startup/skin-scale-override-wins-over-persisted-doublesize",
			test_skin_scale_override_wins_over_persisted_doublesize);
	g_test_add_func("/hidpi-startup/autoscale-clears-persisted-doublesize",
			test_autoscale_clears_persisted_doublesize);
	g_test_add_func("/hidpi-startup/legacy-opt-out-doublesize-is-baseline",
			test_legacy_opt_out_doublesize_is_baseline);
	g_test_add_func("/hidpi-startup/skin-enlarge-adds-one-step",
			test_skin_enlarge_adds_one_step);
	g_test_add_func("/hidpi-startup/skin-enlarge-caps-at-triple-size",
			test_skin_enlarge_caps_at_triple_size);
	g_test_add_func("/hidpi-startup/first-run-uses-autoscale-baseline",
			test_first_run_uses_autoscale_baseline);
	g_test_add_func("/hidpi-startup/gdk-scale-keeps-device-size",
			test_gdk_scale_keeps_documented_device_size);
	g_test_add_func("/hidpi-startup/gdk-scale-click-reaches-skin-widgets",
			test_gdk_scale_click_reaches_skin_widgets);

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
