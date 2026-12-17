/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <X11/Xlib.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "test-vis-server.h"
#include "test-x11-capture.h"
#include "libxmms/ctrlproto.h"
#include "libxmms/visclient.h"
#include "xmms/vis_host_plugins.h"

#ifndef VIS_BINARY
#define VIS_BINARY "../vis/xmms-vis"
#endif
#ifndef VIS_CHRISTMAS_TREE_MODULE
#define VIS_CHRISTMAS_TREE_MODULE \
	"../vis/plugins/christmas_tree/.libs/libchristmas_tree_vis.so"
#endif
#ifndef VIS_CHRISTMAS_TREE_ASSET
#define VIS_CHRISTMAS_TREE_ASSET \
	"../vis/plugins/christmas_tree/assets/christmas_tree.glb"
#endif

#define VIS_WAIT_ATTEMPTS 250
#define VIS_WAIT_DELAY_US 20000
#define GREEN_SAMPLE_THRESHOLD 200
#define SKY_SAMPLE_THRESHOLD 1000
#define SNOW_SAMPLE_THRESHOLD 150
#define WARM_SAMPLE_THRESHOLD 100
#define GREEN_THRESHOLD 30

typedef struct
{
	guint green;
	guint sky;
	guint snow;
	guint warm;
} SceneColours;

static SceneColours sample_scene_colours(Display *display, Window window)
{
	XImage *image = test_grab_window(display, window);
	SceneColours colours = { 0, 0, 0, 0 };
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

static gboolean scene_colours_visible(const SceneColours *colours)
{
	return colours->green >= GREEN_SAMPLE_THRESHOLD &&
	       colours->sky >= SKY_SAMPLE_THRESHOLD &&
	       colours->snow >= SNOW_SAMPLE_THRESHOLD &&
	       colours->warm >= WARM_SAMPLE_THRESHOLD;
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

		g_test_message("colours at %ux%u: green=%u sky=%u snow=%u "
			       "warm=%u", width, height, colours.green,
			       colours.sky, colours.snow, colours.warm);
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
	g_assert_cmpstr(info->name, ==, "Christmas Tree");
	g_assert_cmpstr(info->description, ==,
			"3D Christmas tree visualization");
	g_assert_cmpuint(info->width, ==, 960);
	g_assert_cmpuint(info->height, ==, 720);
	g_assert_cmpuint(info->refresh_ms, ==, 16);
	g_assert_cmpuint(info->wants, ==, XMMS_VIS_CLIENT_WANT_FREQ);
	g_assert_cmpuint(info->pcm_channels, ==, 1);
	g_assert_cmpuint(info->freq_channels, ==, 1);
	g_assert_true(info->init && info->cleanup && info->render);
	g_assert_true(info->render_gl != NULL);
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
			      "3D Christmas tree visualization") == 0 &&
		    g_str_has_suffix(entry->path,
				     "vis/plugins/christmas_tree/.libs/"
				     "libchristmas_tree_vis.so"))
			found = TRUE;
	}
	g_assert_true(found);
}

static void prepare_data_root(const gchar *runtime_directory,
			      gchar **data_root_out)
{
	gchar *data_root = g_build_filename(runtime_directory, "data", NULL);
	gchar *plugin_dir = g_build_filename(data_root, "christmas_tree", NULL);
	gchar *target = g_build_filename(plugin_dir, "christmas_tree.glb", NULL);
	gchar *contents = NULL;
	gsize length = 0;
	gboolean loaded;

	g_assert_cmpint(g_mkdir_with_parents(plugin_dir, 0700), ==, 0);
	loaded = g_file_get_contents(VIS_CHRISTMAS_TREE_ASSET, &contents,
				     &length, NULL);
	g_assert_true(loaded);
	loaded = g_file_set_contents(target, contents, length, NULL);
	g_assert_true(loaded);
	g_free(contents);
	g_free(target);
	g_free(plugin_dir);
	*data_root_out = data_root;
}

static void test_christmas_tree_vis_client(void)
{
	TestVisServer server;
	gint session = 6400 + (gint) (getpid() % 500);
	gchar *session_text;
	gchar template[] = "/tmp/xmms-vis-christmas-tree-XXXXXX";
	gchar *log_path;
	gchar *display_name = NULL;
	gchar *runtime_directory;
	gchar *data_root;
	Display *display;
	GPid xvfb = 0;
	GPid host = 0;
	Window window;
	guint16 wants;
	guint16 pcm_channels;
	guint16 freq_channels;

	test_descriptor();
	test_registry_discovery();
	runtime_directory = g_mkdtemp(template);
	g_assert_nonnull(runtime_directory);
	runtime_directory = g_strdup(runtime_directory);
	g_setenv("HOME", runtime_directory, TRUE);
	g_setenv("TMPDIR", runtime_directory, TRUE);
	prepare_data_root(runtime_directory, &data_root);

	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);

	session_text = g_strdup_printf("%d", session);
	test_vis_server_start(&server, session);
	test_vis_server_set_valid(&server, TRUE);

	log_path = g_build_filename(runtime_directory, "xmms-vis.log", NULL);
	{
		const gchar *arguments[] = {
			VIS_BINARY, "-s", session_text, "-p",
			VIS_CHRISTMAS_TREE_MODULE, NULL
		};

		test_spawn_on_display(display_name, arguments,
				      "GDK_BACKEND", "x11",
				      "XMMS_DATA_DIR", data_root,
				      log_path, &host);
	}

	window = test_wait_for_window_attempts(display,
					       "Christmas Tree",
					       VIS_WAIT_ATTEMPTS);
	g_assert_cmpuint(window, !=, None);
	assert_scene_at_size(display, window, FALSE, 960, 720);
	test_vis_server_last_request(&server, &wants, &pcm_channels,
				     &freq_channels);
	g_assert_cmpuint(wants, ==, XMMS_CTRL_VIS_WANT_FREQ);
	g_assert_cmpuint(pcm_channels, ==, 1);
	g_assert_cmpuint(freq_channels, ==, 1);

	assert_scene_at_size(display, window, TRUE, 1280, 1024);
	assert_scene_at_size(display, window, TRUE, 1024, 768);
	assert_scene_at_size(display, window, TRUE, 600, 900);
	g_assert_true(test_child_alive(host));

	XUnmapWindow(display, window);
	XSync(display, False);
	g_usleep(300000);
	XMapWindow(display, window);
	XSync(display, False);
	assert_scene_at_size(display, window, FALSE, 600, 900);
	g_assert_true(test_child_alive(host));

	test_vis_server_stop(&server);
	g_assert_true(test_wait_child_exits(host));
	g_spawn_close_pid(host);
	g_assert_cmpuint(test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 "Christmas Tree"),
			 ==, None);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);

	XCloseDisplay(display);
	g_free(session_text);
	g_free(log_path);
	g_free(display_name);
	g_free(data_root);
	test_terminate_child(xvfb);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/vischristmastree/lifecycle",
			test_christmas_tree_vis_client);
	return g_test_run();
}
