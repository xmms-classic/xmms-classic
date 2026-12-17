/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <glib.h>
#include <string.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "test-vis-server.h"

#ifndef VIS_BINARY
#define VIS_BINARY "../vis/xmms-vis"
#endif
#ifndef VIS_CHRISTMAS_TREE_MODULE
#define VIS_CHRISTMAS_TREE_MODULE \
	"../vis/plugins/christmas_santa_dj/.libs/libchristmas_santa_dj_vis.so"
#endif

#define WINDOW_WAIT_ATTEMPTS 250
#define WINDOW_WAIT_DELAY_US 20000

static void test_santa_dj_window_icon(void)
{
	TestVisServer server;
	gint session = 6200 + (gint) (getpid() % 500);
	gchar *session_text;
	gchar template[] = "/tmp/xmms-vis-icon-XXXXXX";
	gchar *log_path;
	gchar *display_name = NULL;
	gchar *runtime_directory;
	Display *display;
	GPid xvfb = 0;
	GPid host = 0;
	Window window;
	XClassHint class_hint = { 0 };
	Atom type;
	int format;
	gulong items, remaining, offset;
	guchar *data = NULL;
	guint icon_count = 0;
	gboolean saw_transparent = FALSE;
	gboolean saw_opaque = FALSE;
	gchar *desktop_path;
	gchar *launcher_icon;
	gchar *desktop_contents = NULL;
	gboolean desktop_ok;
	gboolean icon_ok;

	runtime_directory = g_mkdtemp(template);
	g_assert_nonnull(runtime_directory);
	runtime_directory = g_strdup(runtime_directory);
	g_setenv("HOME", runtime_directory, TRUE);
	g_setenv("TMPDIR", runtime_directory, TRUE);
	g_unsetenv("XMMS_DATA_DIR");

	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);

	session_text = g_strdup_printf("%d", session);
	test_vis_server_start(&server, session);
	test_vis_server_set_valid(&server, FALSE);
	log_path = g_build_filename(runtime_directory, "xmms-vis.log", NULL);
	{
		const gchar *arguments[] = {
			VIS_BINARY, "-s", session_text, "-p",
			VIS_CHRISTMAS_TREE_MODULE, NULL
		};

		test_spawn_on_display(display_name, arguments,
				      "GDK_BACKEND", "x11", NULL, NULL,
				      log_path, &host);
	}
	window = test_wait_for_window_attempts(display,
					       "Santa DJ Visualization",
					       WINDOW_WAIT_ATTEMPTS);
	g_assert_cmpuint(window, !=, None);

	desktop_path = g_build_filename(
		runtime_directory, ".local", "share", "applications",
		"santa-dj-visualization.desktop", NULL);
	desktop_ok = g_file_get_contents(desktop_path, &desktop_contents,
					 NULL, NULL);
	g_assert_true(desktop_ok);
	g_assert_nonnull(strstr(desktop_contents, "Exec=/"));
	g_assert_nonnull(strstr(desktop_contents,
				"Icon=santa-dj-visualization\n"));
	g_assert_nonnull(strstr(desktop_contents,
				"StartupWMClass=santa-dj-visualization\n"));
	g_free(desktop_contents);
	g_free(desktop_path);
	launcher_icon = g_build_filename(
		runtime_directory, ".local", "share", "icons", "hicolor",
		"512x512", "apps", "santa-dj-visualization.png", NULL);
	icon_ok = g_file_test(launcher_icon, G_FILE_TEST_IS_REGULAR);
	g_assert_true(icon_ok);
	g_free(launcher_icon);

	g_assert_true(XGetClassHint(display, window, &class_hint));
	g_assert_cmpstr(class_hint.res_name, ==, "santa-dj-visualization");
	g_assert_cmpstr(class_hint.res_class, ==, "santa-dj-visualization");
	XFree(class_hint.res_name);
	XFree(class_hint.res_class);

	g_assert_cmpint(XGetWindowProperty(
				display, window,
				XInternAtom(display, "_NET_WM_ICON", False),
				0, 1 << 20, False, XA_CARDINAL, &type,
				&format, &items, &remaining, &data),
			==, Success);
	g_assert_nonnull(data);
	g_assert_cmpint(format, ==, 32);
	g_assert_cmpuint(remaining, ==, 0);
	for (offset = 0; offset + 1 < items;)
	{
		const gulong *values = (const gulong *) data;
		guint width = values[offset];
		guint height = values[offset + 1];
		guint pixel;
		guint transparent = 0;
		guint opaque = 0;

		offset += 2;
		g_assert_true(offset + (gulong) width * height <= items);
		for (pixel = 0; pixel < width * height; pixel++)
		{
			guint alpha = values[offset + pixel] >> 24;

			if (alpha < 16)
				transparent++;
			if (alpha > 200)
				opaque++;
		}
		if (width == 128 && height == 128)
		{
			saw_transparent = transparent > 0;
			saw_opaque = opaque > 0;
		}
		offset += (gulong) width * height;
		icon_count++;
	}
	g_assert_cmpuint(icon_count, ==, 5);
	g_assert_true(saw_transparent);
	g_assert_true(saw_opaque);
	XFree(data);

	test_vis_server_stop(&server);
	g_assert_true(test_wait_child_exits(host));
	g_spawn_close_pid(host);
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
	g_test_add_func("/vis-app-icon/santa-dj-window-icon",
			test_santa_dj_window_icon);
	return g_test_run();
}
