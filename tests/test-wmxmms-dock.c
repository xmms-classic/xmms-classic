#include <X11/Xlib.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>

#include "test-ctrlserver-subscriptions.h"
#include "test-spawn-common.h"
#include "wmx-fake-server.h"

#ifndef WMXMMS_BINARY
#define WMXMMS_BINARY "../wmxmms/wmxmms"
#endif
#ifndef WMXMMS_ICON
#define WMXMMS_ICON "../../wmxmms/wmxmms.xpm"
#endif

#define DOCK_WAIT_ATTEMPTS 500
#define DOCK_WAIT_DELAY_US 20000
#define DOCK_ORIGIN_X 120
#define DOCK_ORIGIN_Y 120

static gchar *runtime_directory;

static Window find_dock_window(Display *display, Window window,
			       const gchar *title, gint want_x, gint want_y)
{
	XWindowAttributes attributes;
	Window root;
	Window parent;
	Window *children = NULL;
	guint child_count = 0;
	guint i;
	gchar *name = NULL;
	Window found = None;

	if (XFetchName(display, window, &name) && name)
	{
		if (!strcmp(name, title) &&
		    XGetWindowAttributes(display, window, &attributes) &&
		    attributes.map_state == IsViewable)
		{
			Window child;
			gint root_x = 0;
			gint root_y = 0;

			XTranslateCoordinates(display, window,
					      DefaultRootWindow(display), 0, 0,
					      &root_x, &root_y, &child);
			if (root_x == want_x && root_y == want_y)
				found = window;
		}
		XFree(name);
	}
	if (found != None)
		return found;
	if (!XQueryTree(display, window, &root, &parent, &children,
			&child_count))
		return None;
	for (i = 0; i < child_count && found == None; i++)
		found = find_dock_window(display, children[i], title, want_x,
					 want_y);
	if (children)
		XFree(children);
	return found;
}

static Window wait_dock_window(Display *display, const gchar *title)
{
	guint attempt;

	for (attempt = 0; attempt < DOCK_WAIT_ATTEMPTS; attempt++)
	{
		Window window = find_dock_window(display,
						 DefaultRootWindow(display),
						 title, DOCK_ORIGIN_X,
						 DOCK_ORIGIN_Y);

		if (window != None)
			return window;
		g_usleep(DOCK_WAIT_DELAY_US);
	}
	return None;
}

typedef gboolean (*FakePredicate)(WmxFakeServer *fake);

static gboolean wait_fake(FakePredicate predicate, WmxFakeServer *fake,
			  gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
		(gint64) timeout_ms * 1000;

	while (g_get_monotonic_time() < deadline)
	{
		if (predicate(fake))
			return TRUE;
		g_usleep(5000);
	}
	return predicate(fake);
}

static gboolean subscribed_seen(WmxFakeServer *fake)
{
	return wmx_fake_server_subscribe_count(fake) >= 1;
}

static gboolean legacy_seen(WmxFakeServer *fake)
{
	return wmx_fake_server_ping_count(fake) >= 1;
}

static gboolean final_volume_and_stop(WmxFakeServer *fake,
				      gint expected_volume)
{
	return wmx_fake_server_last_volume(fake) == expected_volume &&
	       wmx_fake_server_count(fake, CMD_STOP) >= 1;
}

static gboolean subscribed_done(WmxFakeServer *fake)
{
	return final_volume_and_stop(fake, 95);
}

static gboolean legacy_done(WmxFakeServer *fake)
{
	return final_volume_and_stop(fake, 80);
}

static void translate_point(Display *display, Window window, gint x, gint y,
			    gint *root_x, gint *root_y)
{
	Window child;

	XTranslateCoordinates(display, window, DefaultRootWindow(display), x,
			      y, root_x, root_y, &child);
}

static void drag_volume(Display *display, Window window, gint from_y,
			gint to_y)
{
	gint root_x;
	gint root_y;
	gint step;

	translate_point(display, window, 13, from_y, &root_x, &root_y);
	test_fake_pointer(display, root_x, root_y);
	XSync(display, False);
	g_usleep(30000);
	test_fake_button(display, 1, TRUE);
	XSync(display, False);
	g_usleep(30000);
	for (step = 1; step <= 6; step++)
	{
		gint y = from_y + ((to_y - from_y) * step) / 6;

		translate_point(display, window, 13, y, &root_x, &root_y);
		test_fake_pointer(display, root_x, root_y);
		XSync(display, False);
		g_usleep(20000);
	}
	test_fake_button(display, 1, FALSE);
	XSync(display, False);
	g_usleep(50000);
}

static void click_button(Display *display, Window window, gint x, gint y)
{
	gint root_x;
	gint root_y;

	translate_point(display, window, x, y, &root_x, &root_y);
	test_fake_pointer(display, root_x, root_y);
	XSync(display, False);
	g_usleep(30000);
	test_fake_button(display, 1, TRUE);
	XSync(display, False);
	g_usleep(30000);
	test_fake_button(display, 1, FALSE);
	XSync(display, False);
	g_usleep(60000);
}

static gboolean check_order(WmxFakeServer *fake, const guint16 *expected,
			    guint expected_count)
{
	guint16 seen[8];
	guint seen_count = 0;
	guint index;

	for (index = 0; index < wmx_fake_server_command_count(fake); index++)
	{
		guint16 command;
		gint value;
		gchar *text = NULL;

		g_assert_true(wmx_fake_server_command_at(fake, index, &command,
							 &value, &text));
		g_free(text);
		if (command == CMD_PLAYLIST_NEXT || command == CMD_PLAY ||
		    command == CMD_PAUSE || command == CMD_STOP)
		{
			g_assert_cmpuint(seen_count, <, G_N_ELEMENTS(seen));
			seen[seen_count++] = command;
		}
	}
	if (seen_count != expected_count)
		return FALSE;
	return memcmp(seen, expected, expected_count * sizeof (seen[0])) == 0;
}

static gboolean window_viewable(Display *display, Window window)
{
	XWindowAttributes attributes;
	Window root;
	Window parent;
	Window *children = NULL;
	guint child_count = 0;
	guint i;
	gboolean viewable;

	if (!XGetWindowAttributes(display, window, &attributes))
		return FALSE;
	viewable = attributes.map_state == IsViewable;
	if (!XQueryTree(display, window, &root, &parent, &children,
			&child_count))
		return viewable;
	for (i = 0; i < child_count && !viewable; i++)
		viewable = window_viewable(display, children[i]);
	if (children)
		XFree(children);
	return viewable;
}

static void test_slow_subscribed_dock(void)
{
	static const guint16 order[] = {
		CMD_PLAYLIST_NEXT, CMD_PLAY, CMD_PAUSE, CMD_STOP
	};
	gchar *display_name = NULL;
	gchar *log_path;
	gchar *session_text;
	gint session = subscription_session();
	Display *display;
	GPid xvfb = 0;
	GPid dock = 0;
	WmxFakeServer *fake;
	const gchar *args[7];
	Window window;

	fake = wmx_fake_server_new(session, WMX_FAKE_SUBSCRIBED);
	wmx_fake_server_set_playlist(fake, 2, 3, 10000);
	wmx_fake_server_set_volume(fake, 30, 30);
	wmx_fake_server_set_output_time(fake, 200);
	wmx_fake_server_set_title(fake, "Initial");
	wmx_fake_server_set_delay(fake, -1, 300);
	wmx_fake_server_start(fake);
	session_text = g_strdup_printf("%d", session);
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	log_path = g_build_filename(runtime_directory, "wmx-subscribed.log",
				    NULL);
	args[0] = WMXMMS_BINARY;
	args[1] = "-s";
	args[2] = session_text;
	args[3] = "-i";
	args[4] = WMXMMS_ICON;
	args[5] = "-g";
	args[6] = "+120+120";
	{
		const gchar *full_args[] = {
			args[0], args[1], args[2], args[3], args[4], args[5],
			args[6], NULL
		};

		test_spawn_on_display(display_name, full_args, NULL, NULL, NULL,
				      NULL, log_path, &dock);
	}
	window = wait_dock_window(display, "wmxmms");
	g_assert_cmpuint(window, !=, None);
	g_assert_true(wait_fake(subscribed_seen, fake, 3000));
	g_usleep(350000);
	wmx_fake_server_push_position(fake, 300);
	wmx_fake_server_push_position(fake, 450);
	drag_volume(display, window, 48, 14);
	wmx_fake_server_push_position(fake, 600);
	click_button(display, window, 37, 47);
	click_button(display, window, 25, 33);
	click_button(display, window, 37, 33);
	click_button(display, window, 49, 47);
	g_assert_true(wait_fake(subscribed_done, fake, 6000));
	g_assert_true(check_order(fake, order, G_N_ELEMENTS(order)));
	g_assert_cmpuint(wmx_fake_server_count(fake, CMD_SET_VOLUME), <=, 5);
	g_assert_true(test_child_alive(dock));
	g_assert_true(window_viewable(display, window));
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	test_terminate_child(dock);
	g_spawn_close_pid(dock);
	wmx_fake_server_stop(fake);
	wmx_fake_server_free(fake);
	XCloseDisplay(display);
	g_free(log_path);
	g_free(session_text);
	g_free(display_name);
	test_terminate_child(xvfb);
}

static void test_legacy_fallback_dock(void)
{
	static const guint16 order[] = {
		CMD_PLAYLIST_NEXT, CMD_PLAY, CMD_PAUSE, CMD_STOP
	};
	gchar *display_name = NULL;
	gchar *log_path;
	gchar *session_text;
	gint session = subscription_session();
	Display *display;
	GPid xvfb = 0;
	GPid dock = 0;
	WmxFakeServer *fake;
	const gchar *full_args[8];
	Window window;

	fake = wmx_fake_server_new(session, WMX_FAKE_LEGACY);
	wmx_fake_server_set_playlist(fake, 1, 2, 8000);
	wmx_fake_server_set_volume(fake, 25, 25);
	wmx_fake_server_set_output_time(fake, 500);
	wmx_fake_server_set_title(fake, "Legacy");
	wmx_fake_server_set_delay(fake, -1, 300);
	wmx_fake_server_start(fake);
	session_text = g_strdup_printf("%d", session);
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	log_path = g_build_filename(runtime_directory, "wmx-legacy.log", NULL);
	full_args[0] = WMXMMS_BINARY;
	full_args[1] = "-s";
	full_args[2] = session_text;
	full_args[3] = "-i";
	full_args[4] = WMXMMS_ICON;
	full_args[5] = "-g";
	full_args[6] = "+120+120";
	full_args[7] = NULL;
	test_spawn_on_display(display_name, full_args, NULL, NULL, NULL, NULL,
			      log_path, &dock);
	window = wait_dock_window(display, "wmxmms");
	g_assert_cmpuint(window, !=, None);
	g_assert_true(wait_fake(legacy_seen, fake, 3000));
	g_usleep(500000);
	drag_volume(display, window, 45, 20);
	click_button(display, window, 37, 47);
	click_button(display, window, 25, 33);
	click_button(display, window, 37, 33);
	click_button(display, window, 49, 47);
	g_assert_true(wait_fake(legacy_done, fake, 6000));
	g_assert_true(check_order(fake, order, G_N_ELEMENTS(order)));
	g_assert_cmpuint(wmx_fake_server_count(fake, CMD_SET_VOLUME), <=, 5);
	g_assert_cmpint(wmx_fake_server_ping_count(fake), >, 1);
	g_assert_true(test_child_alive(dock));
	g_assert_true(window_viewable(display, window));
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	test_terminate_child(dock);
	g_spawn_close_pid(dock);
	wmx_fake_server_stop(fake);
	wmx_fake_server_free(fake);
	XCloseDisplay(display);
	g_free(log_path);
	g_free(session_text);
	g_free(display_name);
	test_terminate_child(xvfb);
}

int main(int argc, char **argv)
{
	gchar template[] = "/tmp/xmms-wmxmms-dock-XXXXXX";

	runtime_directory = mkdtemp(template);
	g_assert_nonnull(runtime_directory);
	runtime_directory = g_strdup(runtime_directory);
	g_setenv("HOME", runtime_directory, TRUE);
	g_setenv("TMPDIR", runtime_directory, TRUE);
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("SNAP_INSTANCE_NAME");
	signal(SIGPIPE, SIG_IGN);
	g_test_init(&argc, &argv, NULL);
	g_log_set_always_fatal(G_LOG_LEVEL_ERROR | G_LOG_LEVEL_CRITICAL);
	g_test_add_func("/wmxmms-dock/slow-subscribed",
			test_slow_subscribed_dock);
	g_test_add_func("/wmxmms-dock/legacy-fallback",
			test_legacy_fallback_dock);
	{
		gint result = g_test_run();

		test_remove_tree(runtime_directory);
		g_free(runtime_directory);
		return result;
	}
}
