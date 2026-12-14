#include <X11/Xlib.h>
#include <gmodule.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "test-x11-capture.h"
#include "xmms/plugin.h"
#include "xmms/vis_frame.h"

#ifndef OPENGL_PLUGIN_PATH
#define OPENGL_PLUGIN_PATH \
	"../Visualization/opengl_spectrum/.libs/libogl_spectrum.so"
#endif

#define OPENGL_WAIT_ATTEMPTS 250
#define OPENGL_WAIT_DELAY_US 20000

static gint frame_source_calls;

/* The plugin pulls frames from the core through this weak reference. */
void vis_frame_compute(gboolean want_pcm, gint pcm_channels,
		       gboolean want_freq, gint freq_channels,
		       gint16 pcm[2][VIS_FRAME_PCM_SAMPLES],
		       gint16 freq[2][VIS_FRAME_FREQ_BINS])
{
	(void) want_pcm;
	(void) pcm_channels;
	(void) want_freq;
	(void) freq_channels;
	(void) pcm;
	memset(freq, 0, 2 * VIS_FRAME_FREQ_BINS * sizeof (gint16));
	freq[0][3] = 1 << 12;
	g_atomic_int_inc(&frame_source_calls);
}

static gboolean wait_for_frame_source(void)
{
	guint attempt;

	for (attempt = 0; attempt < OPENGL_WAIT_ATTEMPTS; attempt++)
	{
		if (g_atomic_int_get(&frame_source_calls) > 0)
			return TRUE;
		g_usleep(OPENGL_WAIT_DELAY_US);
	}
	return FALSE;
}

static VisPlugin *load_plugin(GModule **module)
{
	typedef VisPlugin *(*InfoFunc)(void);
	gpointer symbol = NULL;
	InfoFunc info;

	*module = g_module_open(OPENGL_PLUGIN_PATH, G_MODULE_BIND_LAZY);
	g_assert_nonnull(*module);
	g_assert_true(g_module_symbol(*module, "get_vplugin_info", &symbol));
	info = (InfoFunc) symbol;
	return info();
}

static gboolean window_has_colour(Display *display, Window window)
{
	XImage *image = test_grab_window(display, window);
	gboolean found = FALSE;
	gint x;
	gint y;

	if (!image)
		return FALSE;
	for (y = 0; y < image->height && !found; y += 8)
	{
		for (x = 0; x < image->width; x += 8)
		{
			gulong pixel = XGetPixel(image, x, y);
			guchar red = test_pixel_channel(pixel, image->red_mask);
			guchar green = test_pixel_channel(pixel, image->green_mask);
			guchar blue = test_pixel_channel(pixel, image->blue_mask);

			if (red > 16 || green > 16 || blue > 16)
			{
				found = TRUE;
				break;
			}
		}
	}
	XDestroyImage(image);
	return found;
}

static gboolean wait_for_colour(Display *display, Window window)
{
	guint attempt;

	for (attempt = 0; attempt < OPENGL_WAIT_ATTEMPTS; attempt++)
	{
		if (window_has_colour(display, window))
			return TRUE;
		g_usleep(OPENGL_WAIT_DELAY_US);
	}
	return FALSE;
}

static glong frame_difference(Display *display, Window window)
{
	XImage *first = test_grab_window(display, window);
	XImage *second;
	glong difference;

	if (!first)
		return 0;
	g_usleep(300000);
	second = test_grab_window(display, window);
	if (!second)
	{
		XDestroyImage(first);
		return 0;
	}
	difference = test_count_pixel_diffs(first, second);
	XDestroyImage(first);
	XDestroyImage(second);
	return difference;
}

static void test_inprocess_opengl_resize(void)
{
	gchar template[] = "/tmp/xmms-opengl-resize-XXXXXX";
	gchar *runtime_directory;
	gchar *display_name = NULL;
	Display *display;
	GModule *module = NULL;
	VisPlugin *plugin;
	GPid xvfb = 0;
	Window window;

	runtime_directory = g_mkdtemp(template);
	g_assert_nonnull(runtime_directory);
	runtime_directory = g_strdup(runtime_directory);
	g_setenv("HOME", runtime_directory, TRUE);
	g_setenv("TMPDIR", runtime_directory, TRUE);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	g_setenv("DISPLAY", display_name, TRUE);
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);

	plugin = load_plugin(&module);
	g_assert_nonnull(plugin);
	g_assert_nonnull(plugin->init);
	g_assert_nonnull(plugin->cleanup);
	g_atomic_int_set(&frame_source_calls, 0);
	plugin->init();

	window = test_wait_for_window_attempts(display,
					       "OpenGL Spectrum analyzer",
					       OPENGL_WAIT_ATTEMPTS);
	g_assert_cmpuint(window, !=, None);
	g_assert_true(wait_for_colour(display, window));
	g_assert_true(wait_for_frame_source());
	g_assert_cmpint(frame_difference(display, window), >, 0);

	XResizeWindow(display, window, 900, 700);
	XSync(display, False);
	g_assert_true(wait_for_colour(display, window));
	g_assert_cmpint(frame_difference(display, window), >, 0);

	XUnmapWindow(display, window);
	XSync(display, False);
	g_usleep(300000);
	g_atomic_int_set(&frame_source_calls, 0);
	XMapWindow(display, window);
	XSync(display, False);
	g_assert_true(wait_for_colour(display, window));
	g_assert_true(wait_for_frame_source());
	g_assert_cmpint(frame_difference(display, window), >, 0);

	plugin->cleanup();
	g_assert_cmpuint(test_wait_for_window_attempts(display,
						       "OpenGL Spectrum analyzer",
						       20), ==, None);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	/* Keep the module loaded; unloading GLX drivers at exit is unsafe. */

	XCloseDisplay(display);
	g_free(display_name);
	test_terminate_child(xvfb);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/opengl/resize", test_inprocess_opengl_resize);
	return g_test_run();
}
