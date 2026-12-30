#include <X11/Xlib.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>

#include "test-ctrlserver-subscriptions.h"
#include "test-spawn-common.h"
#include "wmx-fake-server.h"
#include "wmx-fake-test.h"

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

static const guint16 dock_order_commands[] = {
	CMD_PLAYLIST_NEXT, CMD_PLAY, CMD_PAUSE, CMD_STOP
};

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

typedef struct
{
	WmxFakeMode mode;
	const gchar *log_name;
	const gchar *title;
	gint playlist_pos, playlist_length, track_ms;
	gint volume, output_time;
	gint settle_us, drag_from_y, drag_to_y;
	gboolean push_positions, check_pings;
}
DockCase;

static void run_dock_case(const DockCase *test)
{
	static const guint16 order[] = {
		CMD_PLAYLIST_NEXT, CMD_PLAY, CMD_PAUSE, CMD_STOP
	};
	WmxFakePredicate seen = test->mode == WMX_FAKE_SUBSCRIBED ?
		subscribed_seen : legacy_seen;
	WmxFakePredicate done = test->mode == WMX_FAKE_SUBSCRIBED ?
		subscribed_done : legacy_done;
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

	fake = wmx_fake_server_new(session, test->mode);
	wmx_fake_server_set_playlist(fake, test->playlist_pos,
				     test->playlist_length, test->track_ms);
	wmx_fake_server_set_volume(fake, test->volume, test->volume);
	wmx_fake_server_set_output_time(fake, test->output_time);
	wmx_fake_server_set_title(fake, test->title);
	wmx_fake_server_set_delay(fake, -1, 300);
	wmx_fake_server_start(fake);
	session_text = g_strdup_printf("%d", session);
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	log_path = g_build_filename(runtime_directory, test->log_name, NULL);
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
	g_assert_true(wmx_fake_wait(seen, fake, 3000));
	g_usleep(test->settle_us);
	if (test->push_positions)
	{
		wmx_fake_server_push_position(fake, 300);
		wmx_fake_server_push_position(fake, 450);
	}
	drag_volume(display, window, test->drag_from_y, test->drag_to_y);
	if (test->push_positions)
		wmx_fake_server_push_position(fake, 600);
	click_button(display, window, 37, 47);
	click_button(display, window, 25, 33);
	click_button(display, window, 37, 33);
	click_button(display, window, 49, 47);
	g_assert_true(wmx_fake_wait(done, fake, 6000));
	g_assert_true(wmx_fake_check_order(
		fake, dock_order_commands, G_N_ELEMENTS(dock_order_commands),
		order, G_N_ELEMENTS(order)));
	g_assert_cmpuint(wmx_fake_server_count(fake, CMD_SET_VOLUME), <=, 5);
	if (test->check_pings)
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

static void test_slow_subscribed_dock(void)
{
	static const DockCase test = {
		.mode = WMX_FAKE_SUBSCRIBED,
		.log_name = "wmx-subscribed.log",
		.title = "Initial",
		.playlist_pos = 2,
		.playlist_length = 3,
		.track_ms = 10000,
		.volume = 30,
		.output_time = 200,
		.settle_us = 350000,
		.drag_from_y = 48,
		.drag_to_y = 14,
		.push_positions = TRUE,
	};

	run_dock_case(&test);
}

static void test_legacy_fallback_dock(void)
{
	static const DockCase test = {
		.mode = WMX_FAKE_LEGACY,
		.log_name = "wmx-legacy.log",
		.title = "Legacy",
		.playlist_pos = 1,
		.playlist_length = 2,
		.track_ms = 8000,
		.volume = 25,
		.output_time = 500,
		.settle_us = 500000,
		.drag_from_y = 45,
		.drag_to_y = 20,
		.check_pings = TRUE,
	};

	run_dock_case(&test);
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
