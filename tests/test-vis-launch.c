#include <X11/Xlib.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "test-vis-server.h"
#include "test-x11-capture.h"
#include "libxmms/ctrlproto.h"

#ifndef VIS_BINARY
#define VIS_BINARY "../vis/xmms-vis"
#endif
#ifndef VIS_FIXTURE
#define VIS_FIXTURE "../tests/fixture-vis-client.so"
#endif

#define VIS_WAIT_ATTEMPTS 250
#define VIS_WAIT_DELAY_US 20000

static gboolean window_has_colour(Display *display, Window window,
				  gboolean active)
{
	XImage *image = test_grab_window(display, window);
	gulong pixel;
	guchar red;
	guchar blue;

	if (!image)
		return FALSE;
	pixel = XGetPixel(image, image->width / 2, image->height / 2);
	red = test_pixel_channel(pixel, image->red_mask);
	blue = test_pixel_channel(pixel, image->blue_mask);
	XDestroyImage(image);
	return active ? (red > 200 && blue < 60) :
			(blue > 200 && red < 60);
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

static void test_vis_host_lifecycle(void)
{
	TestVisServer server;
	gint session = 5000 + (gint) (getpid() % 1000);
	gchar *session_text;
	gchar template[] = "/tmp/xmms-vis-launch-XXXXXX";
	gchar *log_path;
	gchar *log_contents;
	gboolean log_read;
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
			VIS_BINARY, "-s", session_text, "-p", VIS_FIXTURE, NULL
		};

		/* The snap uses Cairo for menus and GL for the visualizer. */
		test_spawn_on_display(display_name, arguments, "GDK_BACKEND",
				      "x11", "XMMS_VIS_GSK_RENDERER", "gl",
				      log_path, &host);
	}

	window = test_wait_for_window_attempts(display, "Vis Fixture",
					       VIS_WAIT_ATTEMPTS);
	g_assert_cmpuint(window, !=, None);
	g_assert_true(wait_for_colour(display, window, TRUE));
	test_vis_server_last_request(&server, &wants, &pcm_channels,
				     &freq_channels);
	g_assert_cmpuint(wants, ==, XMMS_CTRL_VIS_WANT_PCM |
			 XMMS_CTRL_VIS_WANT_FREQ);
	g_assert_cmpuint(pcm_channels, ==, 2);
	g_assert_cmpuint(freq_channels, ==, 1);

	XUnmapWindow(display, window);
	XSync(display, False);
	g_usleep(VIS_WAIT_DELAY_US * 5);
	g_assert_cmpuint(test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 "Vis Fixture"), ==, None);
	{
		gint signal_sent = kill(host, SIGUSR1);

		g_assert_cmpint(signal_sent, ==, 0);
	}
	window = test_wait_for_window_attempts(display, "Vis Fixture",
					       VIS_WAIT_ATTEMPTS);
	g_assert_cmpuint(window, !=, None);
	g_assert_true(wait_for_colour(display, window, TRUE));

	test_vis_server_set_valid(&server, FALSE);
	g_assert_true(wait_for_colour(display, window, FALSE));

	test_vis_server_stop(&server);
	g_assert_true(test_wait_child_exits(host));
	g_spawn_close_pid(host);
	g_assert_cmpuint(test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 "Vis Fixture"), ==, None);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);

	XCloseDisplay(display);
	log_read = g_file_get_contents(log_path, &log_contents, NULL, NULL);
	g_free(session_text);
	g_free(log_path);
	g_free(display_name);
	test_terminate_child(xvfb);
	test_remove_tree(runtime_directory);
	g_free(runtime_directory);
	g_assert_true(log_read);
	g_assert_nonnull(strstr(log_contents, "fixture renderer: gl\n"));
	g_free(log_contents);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/vislaunch/lifecycle", test_vis_host_lifecycle);
	return g_test_run();
}
