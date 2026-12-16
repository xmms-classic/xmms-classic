#include <X11/Xlib.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <stdlib.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "test-vis-server.h"
#include "test-x11-capture.h"
#include "libxmms/ctrlproto.h"

#ifndef VIS_BINARY
#define VIS_BINARY "../vis/xmms-vis"
#endif
#ifndef VIS_OPENGL_MODULE
#define VIS_OPENGL_MODULE \
	"../vis/plugins/opengl_spectrum/.libs/libopengl_spectrum_vis.so"
#endif

#define VIS_WAIT_ATTEMPTS 250
#define VIS_WAIT_DELAY_US 20000
#define COLOUR_THRESHOLD 24
#define COLOUR_SAMPLE_THRESHOLD 200

static gboolean window_has_colour(Display *display, Window window,
				  gboolean active)
{
	XImage *image = test_grab_window(display, window);
	gboolean found = FALSE;
	guint coloured = 0;
	gint x;
	gint y;

	if (!image)
		return FALSE;
	for (y = 0; y < image->height && !found; y += 4)
	{
		for (x = 0; x < image->width; x += 4)
		{
			gulong pixel = XGetPixel(image, x, y);
			guchar red = test_pixel_channel(pixel, image->red_mask);
			guchar green = test_pixel_channel(pixel, image->green_mask);
			guchar blue = test_pixel_channel(pixel, image->blue_mask);

			if (red > COLOUR_THRESHOLD || green > COLOUR_THRESHOLD ||
			    blue > COLOUR_THRESHOLD)
			{
				coloured++;
				if (coloured >= COLOUR_SAMPLE_THRESHOLD)
				{
					found = TRUE;
					break;
				}
			}
		}
	}
	XDestroyImage(image);
	return active ? found : !found;
}

static gboolean wait_for_colour(Display *display, Window window,
				gboolean active)
{
	guint attempt;

	for (attempt = 0; attempt < VIS_WAIT_ATTEMPTS; attempt++)
	{
		if (window_has_colour(display, window, active))
			return TRUE;
		g_usleep(VIS_WAIT_DELAY_US);
	}
	return FALSE;
}

static void test_opengl_vis_client(void)
{
	TestVisServer server;
	gint session = 6000 + (gint) (getpid() % 1000);
	gchar *session_text;
	gchar template[] = "/tmp/xmms-vis-opengl-XXXXXX";
	gchar *log_path;
	gchar *display_name = NULL;
	gchar *runtime_directory;
	Display *display;
	GPid xvfb = 0;
	GPid host = 0;
	Window window;
	guint16 wants;
	guint16 pcm_channels;
	guint16 freq_channels;

	runtime_directory = g_mkdtemp(template);
	g_assert_nonnull(runtime_directory);
	runtime_directory = g_strdup(runtime_directory);
	g_setenv("HOME", runtime_directory, TRUE);
	g_setenv("TMPDIR", runtime_directory, TRUE);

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
			VIS_BINARY, "-s", session_text, "-p", VIS_OPENGL_MODULE,
			NULL
		};

		test_spawn_on_display(display_name, arguments, "GDK_BACKEND",
				      "x11", NULL, NULL, log_path, &host);
	}

	window = test_wait_for_window_attempts(display,
					       "OpenGL Spectrum analyzer",
					       VIS_WAIT_ATTEMPTS);
	g_assert_cmpuint(window, !=, None);
	g_assert_true(wait_for_colour(display, window, TRUE));
	test_vis_server_last_request(&server, &wants, &pcm_channels,
				     &freq_channels);
	g_assert_cmpuint(wants, ==, XMMS_CTRL_VIS_WANT_FREQ);
	g_assert_cmpuint(pcm_channels, ==, 1);
	g_assert_cmpuint(freq_channels, ==, 1);

	XResizeWindow(display, window, 1024, 768);
	XSync(display, False);
	g_assert_true(wait_for_colour(display, window, TRUE));
	g_assert_true(test_child_alive(host));

	XUnmapWindow(display, window);
	XSync(display, False);
	g_usleep(300000);
	XMapWindow(display, window);
	XSync(display, False);
	g_assert_true(wait_for_colour(display, window, TRUE));
	g_assert_true(test_child_alive(host));

	test_vis_server_set_valid(&server, FALSE);
	g_assert_true(wait_for_colour(display, window, FALSE));

	test_vis_server_stop(&server);
	g_assert_true(test_wait_child_exits(host));
	g_spawn_close_pid(host);
	g_assert_cmpuint(test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 "OpenGL Spectrum analyzer"),
			 ==, None);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);

	XCloseDisplay(display);
	g_free(session_text);
	g_free(log_path);
	g_free(display_name);
	test_terminate_child(xvfb);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/visopengl/lifecycle", test_opengl_vis_client);
	return g_test_run();
}
