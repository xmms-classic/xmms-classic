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
#include "libxmms/visclient.h"
#include "xmms/vis_host_plugins.h"

#ifndef VIS_BINARY
#define VIS_BINARY "../vis/xmms-vis"
#endif
#ifndef VIS_CHRISTMAS_TREE_MODULE
#define VIS_CHRISTMAS_TREE_MODULE \
	"../plugins/VisClient/libchristmas_santa_dj_vis.so"
#endif

#define VIS_WAIT_ATTEMPTS 250
#define VIS_WAIT_DELAY_US 20000
#define GREEN_SAMPLE_THRESHOLD 200
#define SKY_SAMPLE_THRESHOLD 1000
#define WARM_SAMPLE_THRESHOLD 100
#define BRIGHT_SAMPLE_THRESHOLD 50
#define GREEN_THRESHOLD 30
#define IDLE_FRAME_DELAY_US 250000
#define IDLE_CHANGE_THRESHOLD 20

typedef struct
{
	guint green;
	guint sky;
	guint warm;
	guint bright;
	gulong luminosity;
} SceneColours;

static SceneColours sample_scene_colours(Display *display, Window window)
{
	XImage *image = test_grab_window(display, window);
	SceneColours colours = {0, 0, 0, 0, 0};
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

			colours.luminosity += red + green + blue;
			if (peak > 180)
				colours.bright++;
			if (green > GREEN_THRESHOLD &&
			    green > red + 10 && green > blue + 10)
				colours.green++;
			if (blue > 20 && blue > red + 8 &&
			    blue > green + 4)
				colours.sky++;
			if (red > 120 && red > blue + 40)
				colours.warm++;
		}
	}
	XDestroyImage(image);
	return colours;
}

static void assert_tree_stand(Display *display, Window window)
{
	XImage *image = test_grab_window(display, window);
	guint red = 0;
	guint total = 0;

	g_assert_nonnull(image);
	/* The red cup sits below the trunk at the default 960x720 size. */
	for (gint y = 555; y < 573; y++)
		for (gint x = 248; x < 302; x++)
		{
			gulong pixel = XGetPixel(image, x, y);

			if (test_pixel_channel(pixel, image->red_mask) > 130 &&
			    test_pixel_channel(pixel, image->green_mask) < 85)
				red++;
			total++;
		}
	XDestroyImage(image);
	g_assert_cmpuint(red * 2, >, total);
}

static guint count_scene_changes(Display *display, Window window)
{
	XImage *first = test_grab_window(display, window);
	XImage *second;
	guint changed = 0;
	gint x;
	gint y;

	if (!first)
		return 0;
	g_usleep(IDLE_FRAME_DELAY_US);
	second = test_grab_window(display, window);
	if (!second)
	{
		XDestroyImage(first);
		return 0;
	}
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

static gboolean scene_colours_visible(const SceneColours *colours)
{
	return colours->green >= GREEN_SAMPLE_THRESHOLD &&
	       colours->sky >= SKY_SAMPLE_THRESHOLD &&
	       colours->warm >= WARM_SAMPLE_THRESHOLD &&
	       colours->bright >= BRIGHT_SAMPLE_THRESHOLD;
}

static gboolean wait_for_scene(Display *display, Window window)
{
	guint attempt;

	for (attempt = 0; attempt < VIS_WAIT_ATTEMPTS; attempt++)
	{
		SceneColours colours = sample_scene_colours(display, window);

		if (scene_colours_visible(&colours))
			return TRUE;
		g_usleep(VIS_WAIT_DELAY_US);
	}
	return FALSE;
}

static void assert_scene_at_size(Display *display, Window window,
				 gboolean resize, guint width, guint height)
{
	gboolean visible;

	if (resize)
	{
		XResizeWindow(display, window, width, height);
		XSync(display, False);
	}
	visible = wait_for_scene(display, window);
	if (!visible)
	{
		SceneColours colours = sample_scene_colours(display, window);

		g_test_message("colours at %ux%u: green=%u sky=%u "
			       "warm=%u", width, height, colours.green,
			       colours.sky, colours.warm);
	}
	g_assert_true(visible);
}

static void test_descriptor(void)
{
	GError *error = NULL;
	GModule *module = NULL;
	const XmmsVisClient *info = xmms_vis_client_module_open(
		VIS_CHRISTMAS_TREE_MODULE, &module, &error);

	g_assert_no_error(error);
	g_assert_nonnull(info);
	g_assert_cmpuint(info->abi_version, ==, XMMS_VIS_CLIENT_ABI_VERSION);
	g_assert_cmpstr(info->name, ==, "Santa DJ Visualization");
	g_assert_cmpstr(info->description, ==, "3D Santa DJ visualization");
	g_assert_cmpuint(info->width, ==, 960);
	g_assert_cmpuint(info->height, ==, 720);
	g_assert_cmpuint(info->refresh_ms, ==, 16);
	g_assert_cmpuint(info->wants, ==, XMMS_VIS_CLIENT_WANT_FREQ);
	g_assert_cmpuint(info->pcm_channels, ==, 1);
	g_assert_cmpuint(info->freq_channels, ==, 1);
	g_assert_true(info->init && info->cleanup && info->render);
	g_assert_true(info->render_gl != NULL);
	g_assert_true(xmms_vis_client_has_configure(info));
	g_assert_true(xmms_vis_client_has_about(info));
	g_assert_cmpstr(info->app_id, ==, "santa-dj-visualization");
	g_assert_nonnull(info->icon_path);
	{
		gboolean icon_exists = g_file_test(
			info->icon_path, G_FILE_TEST_IS_REGULAR);
		gboolean icon_suffix = g_str_has_suffix(
			info->icon_path,
			"vis/plugins/christmas_santa_dj/assets/"
			"christmas_santa_dj_icon.png");

		g_assert_true(icon_exists);
		g_assert_true(icon_suffix);
	}
	g_module_close(module);
}

static void test_registry_discovery(void)
{
	GList *plugins;
	GList *node;
	gboolean found = FALSE;

	vis_host_plugins_scan();
	plugins = vis_host_plugins_list();
	for (node = plugins; node; node = node->next)
	{
		VisHostPluginEntry *entry = node->data;

		if (g_strcmp0(entry->description,
			      "3D Santa DJ visualization") == 0 &&
		    (g_strcmp0(entry->path,
			       VIS_CHRISTMAS_TREE_MODULE) == 0 ||
		     g_str_has_suffix(entry->path,
				      "plugins/VisClient/"
				      "libchristmas_santa_dj_vis.so")) &&
		    entry->configurable && entry->aboutable)
			found = TRUE;
	}
	g_assert_true(found);
}

static void test_christmas_santa_dj_vis_client(void)
{
	TestVisServer server;
	gint session = 6400 + (gint) (getpid() % 500);
	gchar *session_text;
	gchar *log_path;
	gchar *control_path;
	gchar *display_name = NULL;
	gchar *runtime_directory;
	Display *display;
	GPid xvfb = 0;
	GPid host = 0;
	Window window;
	guint16 wants;
	guint16 pcm_channels;
	guint16 freq_channels;
	gint16 active_freq[XMMS_CTRL_VIS_FREQ_BINS] = { 0 };
	gint16 silent_freq[XMMS_CTRL_VIS_FREQ_BINS] = { 0 };
	SceneColours active_colours;
	SceneColours idle_colours;
	guint requests;
	guint ticks_hidden;
	guint frames_hidden;
	guint i;

	runtime_directory = vis_test_make_dir(
		"xmms-vis-christmas-tree-XXXXXX");
	g_setenv("HOME", runtime_directory, TRUE);
	g_setenv("TMPDIR", runtime_directory, TRUE);
	g_setenv("XDG_CONFIG_HOME", runtime_directory, TRUE);
	g_unsetenv("XMMS_DATA_DIR");
	test_descriptor();
	test_registry_discovery();

	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);

	session_text = g_strdup_printf("%d", session);
	for (i = 0; i < XMMS_CTRL_VIS_FREQ_BINS; i++)
		active_freq[i] = 24000;
	g_autofree gchar *path = vis_trace_setup(runtime_directory, TRUE);
	test_vis_server_start(&server, session);
	test_vis_server_set_mode(&server, TEST_VIS_SERVER_STREAM);
	test_vis_server_set_frequency(&server, active_freq,
				      XMMS_CTRL_VIS_FREQ_BINS);
	test_vis_server_set_valid(&server, TRUE);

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
				      NULL, NULL, log_path, &host);
	}
	g_unsetenv(VIS_TEST_FRAME_TIMES_ENV);

	window = test_wait_for_window_attempts(display,
					       "Santa DJ Visualization",
					       VIS_WAIT_ATTEMPTS);
	g_assert_cmpuint(window, !=, None);
	assert_scene_at_size(display, window, FALSE, 960, 720);
	test_vis_server_last_request(&server, &wants, &pcm_channels,
				     &freq_channels);
	g_assert_cmpuint(wants, ==, XMMS_CTRL_VIS_WANT_FREQ);
	g_assert_cmpuint(pcm_channels, ==, 1);
	g_assert_cmpuint(freq_channels, ==, 1);
	g_usleep(300000);
	active_colours = sample_scene_colours(display, window);
	g_assert_true(scene_colours_visible(&active_colours));
	assert_tree_stand(display, window);
	{
		guint uploads = vis_trace_count(path, "vis.gl.ticker-upload");
		guint titles = vis_trace_count(path, "vis.title-changed");

		test_vis_server_set_stream_title(&server, 5, "Test Song");
		g_assert_true(vis_trace_wait_increase(path,
						     "vis.title-changed",
						     titles, 2000));
		g_assert_true(vis_trace_wait_increase(path,
						     "vis.gl.ticker-upload",
						     uploads, 2000));
	}

	test_vis_server_set_hold(&server, TRUE);
	g_assert_true(wait_for_server_hold(&server));
	requests = test_vis_server_request_count(&server);
	g_assert_cmpuint(count_scene_changes(display, window), >=,
			 IDLE_CHANGE_THRESHOLD);
	g_assert_cmpuint(test_vis_server_request_count(&server), ==, requests);
	test_vis_server_set_hold(&server, FALSE);
	g_assert_true(wait_for_server_requests(&server, requests));

	test_vis_server_set_valid(&server, FALSE);
	g_usleep(500000);
	assert_scene_at_size(display, window, FALSE, 960, 720);
	idle_colours = sample_scene_colours(display, window);
	g_assert_true(scene_colours_visible(&idle_colours));
	g_test_message("active bright=%u luma=%lu; idle bright=%u luma=%lu",
		       active_colours.bright, active_colours.luminosity,
		       idle_colours.bright, idle_colours.luminosity);
	g_assert_cmpuint(active_colours.bright, >, idle_colours.bright);
	g_assert_cmpuint(count_scene_changes(display, window), >=,
			 IDLE_CHANGE_THRESHOLD);

	test_vis_server_set_frequency(&server, silent_freq,
				      XMMS_CTRL_VIS_FREQ_BINS);
	test_vis_server_set_valid(&server, TRUE);
	assert_scene_at_size(display, window, FALSE, 960, 720);
	g_usleep(300000);
	idle_colours = sample_scene_colours(display, window);
	g_assert_true(scene_colours_visible(&idle_colours));
	g_assert_cmpuint(count_scene_changes(display, window), >=,
			 IDLE_CHANGE_THRESHOLD);
	test_vis_server_set_frequency(&server, active_freq,
				      XMMS_CTRL_VIS_FREQ_BINS);
	for (i = 0; i < 5; i++)
	{
		test_vis_server_set_valid(&server, TRUE);
		g_usleep(60000);
		test_vis_server_set_valid(&server, FALSE);
		g_usleep(60000);
		g_assert_true(test_child_alive(host));
	}
	test_vis_server_set_frequency(&server, active_freq,
				      XMMS_CTRL_VIS_FREQ_BINS);
	test_vis_server_set_valid(&server, TRUE);
	assert_scene_at_size(display, window, TRUE, 1024, 768);
	assert_scene_at_size(display, window, TRUE, 1280, 1024);
	assert_scene_at_size(display, window, TRUE, 1024, 768);
	assert_scene_at_size(display, window, TRUE, 600, 900);
	g_assert_true(test_child_alive(host));

	XUnmapWindow(display, window);
	XSync(display, False);
	g_assert_true(test_vis_server_wait_quiescent(&server, 150,
						     &requests));
	ticks_hidden = vis_trace_count(path, "vis.pending-lock");
	frames_hidden = vis_trace_count(path, "vis.gl.frame");
	g_usleep(300000);
	g_assert_cmpuint(test_vis_server_request_count(&server), ==, requests);
	g_assert_cmpuint(vis_trace_count(path, "vis.pending-lock"), ==,
			 ticks_hidden);
	g_assert_cmpuint(vis_trace_count(path, "vis.gl.frame"), ==,
			 frames_hidden);
	XMapWindow(display, window);
	XSync(display, False);
	assert_scene_at_size(display, window, FALSE, 600, 900);
	g_assert_true(wait_for_server_requests(&server, requests));
	g_assert_true(vis_trace_wait_increase(path, "vis.pending-lock",
					     ticks_hidden, 2000));
	g_assert_true(vis_trace_wait_increase(path, "vis.gl.frame",
					     frames_hidden, 2000));
	g_assert_cmpuint(count_scene_changes(display, window), >=,
			 IDLE_CHANGE_THRESHOLD);
	vis_pressure_exercise(display, window, &server, path, control_path,
			      TRUE);
	g_assert_true(test_child_alive(host));

	test_vis_server_stop(&server);
	g_assert_true(test_wait_child_exits(host));
	g_spawn_close_pid(host);
	vis_trace_check(path, "vis.stream-connected", "vis.client.socket-wait");
	vis_trace_check(path, "vis.client.socket-wait", "vis.client.dispatch");
	vis_trace_check(path, "vis.santa", "vis.client.first-frame");
	vis_trace_check(path, "vis.title-changed", "vis.resize");
	{
		g_autofree gchar *trace = NULL;
		gboolean read_ok = g_file_get_contents(path, &trace, NULL, NULL);

		g_assert_true(read_ok);
		g_assert_nonnull(strstr(trace, "\"stage\":\"vis.santa.quality\""));
		g_assert_nonnull(strstr(trace, "\"detail\":\"full\""));
	}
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
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/vischristmastree/lifecycle",
			test_christmas_santa_dj_vis_client);
	return g_test_run();
}
