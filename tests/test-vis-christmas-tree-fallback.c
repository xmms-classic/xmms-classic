/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include "vis-trace-check.h"
#include <X11/Xlib.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "test-vis-server.h"
#include "test-x11-capture.h"
#include "vis-christmas-pressure.h"
#include "libxmms/ctrlproto.h"

#ifndef VIS_BINARY
#define VIS_BINARY "../vis/xmms-vis"
#endif
#ifndef VIS_CHRISTMAS_TREE_MODULE
#define VIS_CHRISTMAS_TREE_MODULE \
	"../plugins/VisClient/libchristmas_santa_dj_vis.so"
#endif

#define VIS_WAIT_ATTEMPTS 250
#define VIS_WAIT_DELAY_US 20000
#define GREEN_THRESHOLD 30
#define CHANGE_THRESHOLD 10
#define MODEL_GREEN_THRESHOLD 200
#define MODEL_SKY_THRESHOLD 1000
#define MODEL_WARM_THRESHOLD 100
#define MODEL_BRIGHT_THRESHOLD 50
#define IDLE_FRAME_DELAY_US 250000

typedef struct
{
	guint green;
	guint sky;
	guint warm;
	guint snow;
	guint bright;
} PlaceholderColours;

static PlaceholderColours sample_colours(Display *display, Window window)
{
	XImage *image = test_grab_window(display, window);
	PlaceholderColours colours = { 0, 0, 0, 0, 0 };
	gint x;
	gint y;

	if (!image)
		return colours;
	for (y = 0; y < image->height; y += 4)
	{
		for (x = 0; x < image->width; x += 4)
		{
			gulong pixel = XGetPixel(image, x, y);
			guchar red = test_pixel_channel(pixel, image->red_mask);
			guchar green =
				test_pixel_channel(pixel, image->green_mask);
			guchar blue =
				test_pixel_channel(pixel, image->blue_mask);
			guchar peak = MAX(red, MAX(green, blue));

			if (peak > 180)
				colours.bright++;
			if (green > GREEN_THRESHOLD &&
			    green > red + 10 && green > blue + 10)
				colours.green++;
			if (blue > 20 && blue > red + 8 &&
			    blue > green + 4)
				colours.sky++;
			if (red > 120 && green > 130 && blue > 140 &&
			    blue >= red)
				colours.snow++;
			if (red > 120 && red > blue + 40)
				colours.warm++;
		}
	}
	XDestroyImage(image);
	return colours;
}

static gboolean placeholder_visible(const PlaceholderColours *colours)
{
	return colours->green >= 100 && colours->sky >= 500 &&
	       colours->warm >= 30 && colours->snow >= 30 &&
	       colours->bright >= 20;
}

static gboolean wait_for_placeholder(Display *display, Window window)
{
	guint attempt;

	for (attempt = 0; attempt < VIS_WAIT_ATTEMPTS; attempt++)
	{
		PlaceholderColours colours = sample_colours(display, window);

		if (placeholder_visible(&colours))
			return TRUE;
		g_usleep(VIS_WAIT_DELAY_US);
	}
	return FALSE;
}

static gboolean wait_for_model_scene(Display *display, Window window)
{
	guint attempt;

	for (attempt = 0; attempt < VIS_WAIT_ATTEMPTS; attempt++)
	{
		PlaceholderColours colours = sample_colours(display, window);

		if (colours.green >= MODEL_GREEN_THRESHOLD &&
		    colours.sky >= MODEL_SKY_THRESHOLD &&
		    colours.warm >= MODEL_WARM_THRESHOLD &&
		    colours.bright >= MODEL_BRIGHT_THRESHOLD)
			return TRUE;
		g_usleep(VIS_WAIT_DELAY_US);
	}
	return FALSE;
}

static guint count_scene_changes(Display *display, Window window)
{
	XImage *first = test_grab_window(display, window);
	XImage *second;
	guint changed = 0;
	gint x;
	gint y;

	g_usleep(IDLE_FRAME_DELAY_US);
	second = test_grab_window(display, window);
	for (y = 0; y < first->height && y < second->height; y += 4)
	{
		for (x = 0; x < first->width && x < second->width; x += 4)
		{
			gulong a = XGetPixel(first, x, y);
			gulong b = XGetPixel(second, x, y);
			gint dr = abs((gint) test_pixel_channel(
					      a, first->red_mask) -
				      (gint) test_pixel_channel(
					      b, second->red_mask));
			gint dg = abs((gint) test_pixel_channel(
					      a, first->green_mask) -
				      (gint) test_pixel_channel(
					      b, second->green_mask));
			gint db = abs((gint) test_pixel_channel(
					      a, first->blue_mask) -
				      (gint) test_pixel_channel(
					      b, second->blue_mask));

			if (MAX(dr, MAX(dg, db)) >= 8)
				changed++;
		}
	}
	XDestroyImage(first);
	XDestroyImage(second);
	return changed;
}

static gboolean wait_for_server_hold(TestVisServer *server)
{
	guint attempt;

	for (attempt = 0; attempt < VIS_WAIT_ATTEMPTS; attempt++)
	{
		if (test_vis_server_is_holding(server))
			return TRUE;
		g_usleep(VIS_WAIT_DELAY_US);
	}
	return FALSE;
}

static gboolean wait_for_server_requests(TestVisServer *server, guint count)
{
	guint attempt;

	for (attempt = 0; attempt < VIS_WAIT_ATTEMPTS; attempt++)
	{
		if (test_vis_server_request_count(server) > count &&
		    !test_vis_server_is_holding(server))
			return TRUE;
		g_usleep(VIS_WAIT_DELAY_US);
	}
	return FALSE;
}

static void check_delayed_audio_and_hidden_suspension(Display *display,
						      Window window,
						      TestVisServer *server,
						      gboolean model,
						      const gchar *trace_path)
{
	guint requests;
	guint ticks_hidden = 0;
	guint uploads_hidden = 0;
	const gchar *upload_stage = NULL;

	test_vis_server_set_hold(server, TRUE);
	g_assert_true(wait_for_server_hold(server));
	requests = test_vis_server_request_count(server);
	g_assert_cmpuint(count_scene_changes(display, window), >=,
			 CHANGE_THRESHOLD);
	g_assert_cmpuint(test_vis_server_request_count(server), ==, requests);
	test_vis_server_set_hold(server, FALSE);
	g_assert_true(wait_for_server_requests(server, requests));
	if (trace_path && model)
	{
		if (vis_trace_count(trace_path, "vis.texture") > 0)
			upload_stage = "vis.texture";
		else if (vis_trace_count(trace_path, "vis.gl.copy") > 0)
			upload_stage = "vis.gl.copy";
		else
			g_assert_not_reached();
	}

	XUnmapWindow(display, window);
	XSync(display, False);
	g_assert_true(test_vis_server_wait_quiescent(server, 150, &requests));
	if (trace_path)
	{
		ticks_hidden = vis_trace_count(trace_path, "vis.pending-lock");
		if (upload_stage)
			uploads_hidden = vis_trace_count(trace_path,
							 upload_stage);
	}
	g_usleep(300000);
	g_assert_cmpuint(test_vis_server_request_count(server), ==, requests);
	if (trace_path)
	{
		g_assert_cmpuint(vis_trace_count(trace_path, "vis.pending-lock"),
				 ==, ticks_hidden);
		if (upload_stage)
			g_assert_cmpuint(vis_trace_count(trace_path,
							 upload_stage),
					 ==, uploads_hidden);
	}
	XMapWindow(display, window);
	XSync(display, False);
	if (model)
		g_assert_true(wait_for_model_scene(display, window));
	else
		g_assert_true(wait_for_placeholder(display, window));
	g_assert_true(wait_for_server_requests(server, requests));
	if (trace_path)
	{
		g_assert_true(vis_trace_wait_increase(trace_path,
						     "vis.pending-lock",
						     ticks_hidden, 2000));
		if (upload_stage)
			g_assert_true(vis_trace_wait_increase(trace_path,
							     upload_stage,
							     uploads_hidden,
							     2000));
	}
	g_assert_cmpuint(count_scene_changes(display, window), >=,
			 CHANGE_THRESHOLD);
}

static void run_host_case(Display *display, const gchar *display_name,
			  const gchar *runtime_directory,
			  const gchar *data_root, gint session,
			  gboolean resize)
{
	TestVisServer server;
	gchar *session_text = g_strdup_printf("%d", session);
	gchar *log_path = g_build_filename(runtime_directory, "xmms-vis.log",
					   NULL);
	gchar *control_path = g_strdup_printf("%s/frame-times-%d",
					      runtime_directory, session);
	const gchar *arguments[] = {
		VIS_BINARY, "-s", session_text, "-p",
		VIS_CHRISTMAS_TREE_MODULE, NULL
	};
	GPid host = 0;
	Window window;

	g_autofree gchar *path = vis_trace_setup(runtime_directory, resize);
	test_vis_server_start(&server, session);
	test_vis_server_set_valid(&server, TRUE);
	g_unlink(control_path);
	g_setenv(VIS_TEST_FRAME_TIMES_ENV, control_path, TRUE);
	test_spawn_on_display(display_name, arguments, "GDK_BACKEND", "x11",
			      "XMMS_DATA_DIR", data_root, log_path, &host);
	g_unsetenv(VIS_TEST_FRAME_TIMES_ENV);
	window = test_wait_for_window_attempts(display,
					       "Santa DJ Visualization",
					       VIS_WAIT_ATTEMPTS);
	g_assert_cmpuint(window, !=, None);
	if (!wait_for_placeholder(display, window))
	{
		PlaceholderColours colours = sample_colours(display, window);

		g_test_message("placeholder colours: green=%u sky=%u warm=%u "
			       "snow=%u bright=%u",
			       colours.green, colours.sky, colours.warm,
			       colours.snow, colours.bright);
	}
	g_assert_true(wait_for_placeholder(display, window));
	if (resize)
	{
		XResizeWindow(display, window, 1024, 768);
		XSync(display, False);
		g_assert_true(wait_for_placeholder(display, window));
	}
	check_delayed_audio_and_hidden_suspension(display, window, &server,
						  FALSE, resize ? path : NULL);
	if (resize)
		vis_pressure_exercise(display, window, &server, path,
				      control_path, FALSE);
	g_assert_true(test_child_alive(host));
	test_vis_server_stop(&server);
	g_assert_true(test_wait_child_exits(host));
	g_spawn_close_pid(host);
	if (resize)
	{
		vis_trace_check(path, "placeholder", "vis.client.first-frame");
		vis_trace_check(path, "vis.santa.quality",
				"vis.client.first-frame");
	}
	else
		g_assert_cmpint(g_access(path, F_OK), ==, -1);
	g_assert_cmpuint(test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 "Santa DJ Visualization"),
			 ==, None);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	g_free(log_path);
	g_free(control_path);
	g_free(session_text);
}

static void test_christmas_santa_dj_placeholder_fallback(void)
{
	gchar *runtime_directory;
	gchar *missing_root;
	gchar *corrupt_root;
	gchar *corrupt_plugin_dir;
	gchar *corrupt_target;
	gchar *display_name = NULL;
	Display *display;
	GPid xvfb = 0;
	gint session = 7100 + (gint) (getpid() % 500);

	runtime_directory = vis_test_make_dir(
		"xmms-vis-christmas-fallback-XXXXXX");
	g_setenv("HOME", runtime_directory, TRUE);
	missing_root = g_build_filename(runtime_directory, "missing", NULL);
	corrupt_root = g_build_filename(runtime_directory, "corrupt", NULL);
	corrupt_plugin_dir = g_build_filename(corrupt_root, "christmas_santa_dj",
					      NULL);
	corrupt_target = g_build_filename(corrupt_plugin_dir,
					  "christmas_santa_dj.glb", NULL);
	g_assert_cmpint(g_mkdir_with_parents(missing_root, 0700), ==, 0);
	g_assert_cmpint(g_mkdir_with_parents(corrupt_plugin_dir, 0700), ==, 0);
	{
		gboolean written = g_file_set_contents(
			corrupt_target, "not a glTF file", -1, NULL);

		g_assert_true(written);
	}

	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	run_host_case(display, display_name, runtime_directory, missing_root,
		      session, TRUE);
	run_host_case(display, display_name, runtime_directory, corrupt_root,
		      session + 1, FALSE);
	XCloseDisplay(display);
	g_free(corrupt_target);
	g_free(corrupt_plugin_dir);
	g_free(corrupt_root);
	g_free(missing_root);
	g_free(display_name);
	test_terminate_child(xvfb);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
}

static void test_christmas_santa_dj_offscreen_fallback(void)
{
	TestVisServer server;
	gint session = 7600 + (gint) (getpid() % 400);
	gchar *session_text;
	gchar *log_path;
	gchar *control_path;
	gchar *display_name = NULL;
	gchar *runtime_directory;
	Display *display;
	GPid xvfb = 0;
	GPid host = 0;
	Window window;
	gchar *trace;
	gboolean read_ok;

	runtime_directory = vis_test_make_dir(
		"xmms-vis-christmas-offscreen-XXXXXX");
	g_setenv("HOME", runtime_directory, TRUE);
	g_unsetenv("XMMS_DATA_DIR");
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);

	session_text = g_strdup_printf("%d", session);
	test_vis_server_start(&server, session);
	test_vis_server_set_mode(&server, TEST_VIS_SERVER_STREAM);
	test_vis_server_set_valid(&server, TRUE);
	g_autofree gchar *path = vis_trace_setup(runtime_directory, TRUE);
	log_path = g_build_filename(runtime_directory, "xmms-vis.log", NULL);
	control_path = g_build_filename(runtime_directory, "frame-times", NULL);
	g_unlink(control_path);
	g_setenv(VIS_TEST_FRAME_TIMES_ENV, control_path, TRUE);
	{
		const gchar *arguments[] = {
			VIS_BINARY, "-s", session_text, "-p",
			VIS_CHRISTMAS_TREE_MODULE, NULL
		};

		test_spawn_on_display(display_name, arguments,
				      "GDK_BACKEND", "x11",
				      "XMMS_VIS_DISABLE_GL", "1",
				      log_path, &host);
	}
	g_unsetenv(VIS_TEST_FRAME_TIMES_ENV);
	window = test_wait_for_window_attempts(display,
					       "Santa DJ Visualization",
					       VIS_WAIT_ATTEMPTS);
	g_assert_cmpuint(window, !=, None);
	g_assert_true(wait_for_model_scene(display, window));
	check_delayed_audio_and_hidden_suspension(display, window, &server,
						  TRUE, path);
	XResizeWindow(display, window, 1024, 768);
	XSync(display, False);
	g_assert_true(wait_for_model_scene(display, window));
	vis_pressure_exercise(display, window, &server, path, control_path,
			      TRUE);
	g_assert_true(test_child_alive(host));
	test_vis_server_stop(&server);
	g_assert_true(test_wait_child_exits(host));
	g_spawn_close_pid(host);
	vis_trace_check(path, "vis.santa", "vis.client.first-frame");
	read_ok = g_file_get_contents(path, &trace, NULL, NULL);
	g_assert_true(read_ok);
	g_assert_nonnull(strstr(trace, "\"detail\":\"egl\""));
	g_assert_nonnull(strstr(trace, "\"stage\":\"vis.santa.quality\""));
	g_assert_nonnull(strstr(trace, "\"detail\":\"full\""));
	g_assert_nonnull(strstr(trace, "\"stage\":\"vis.gl.ticker-upload\""));
	g_free(trace);
	g_assert_cmpuint(test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 "Santa DJ Visualization"),
			 ==, None);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	g_free(session_text);
	g_free(log_path);
	g_free(control_path);
	g_free(display_name);
	test_terminate_child(xvfb);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
}

int main(int argc, char **argv)
{
	gchar *scratch = vis_test_make_dir("xmms-vis-christmas-suite-XXXXXX");
	gint result;

	g_setenv("TMPDIR", scratch, TRUE);
	g_setenv("XDG_CONFIG_HOME", scratch, TRUE);
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/vischristmastree/placeholder-fallback",
			test_christmas_santa_dj_placeholder_fallback);
	g_test_add_func("/vischristmastree/offscreen-fallback",
			test_christmas_santa_dj_offscreen_fallback);
	result = g_test_run();
	test_remove_tree(scratch);
	g_free(scratch);
	return result;
}
