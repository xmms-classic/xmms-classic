#include <X11/Xlib.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "prefs-fake-server.h"

#ifndef PREFS_BINARY
#define PREFS_BINARY "../prefs/xmms-prefs"
#endif

#define BATCH_WAIT_ATTEMPTS 500
#define BATCH_WAIT_DELAY_US 20000

static const gchar *batch_runtime;

static Window wait_prefs_window(Display *display)
{
	return test_wait_for_window_attempts(display, "Preferences",
					     BATCH_WAIT_ATTEMPTS);
}

static gboolean child_exits(GPid child)
{
	guint attempt;

	for (attempt = 0; attempt < BATCH_WAIT_ATTEMPTS; attempt++)
	{
		if (!test_child_alive(child))
			return TRUE;
		g_usleep(BATCH_WAIT_DELAY_US);
	}
	return FALSE;
}

static Window wait_window_gone(Display *display, const gchar *title)
{
	Window window = None;
	guint attempt;

	for (attempt = 0; attempt < BATCH_WAIT_ATTEMPTS; attempt++)
	{
		window = test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 title);
		if (window == None)
			break;
		g_usleep(BATCH_WAIT_DELAY_US);
	}
	return window;
}

static void send_wm_close(Display *display, Window window)
{
	Atom protocols = XInternAtom(display, "WM_PROTOCOLS", False);
	Atom delete_window = XInternAtom(display, "WM_DELETE_WINDOW", False);
	XEvent event;

	memset(&event, 0, sizeof (event));
	event.xclient.type = ClientMessage;
	event.xclient.window = window;
	event.xclient.message_type = protocols;
	event.xclient.format = 32;
	event.xclient.data.l[0] = (long) delete_window;
	event.xclient.data.l[1] = CurrentTime;
	XSendEvent(display, window, False, NoEventMask, &event);
	XSync(display, False);
}

typedef gboolean (*FakePredicate)(PrefsFakeServer *fake);

static gboolean wait_fake(PrefsFakeServer *fake, FakePredicate predicate,
			  guint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() +
			  (gint64) timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (!predicate(fake) && g_get_monotonic_time() < deadline)
		g_usleep(5000);
	return predicate(fake);
}

static gboolean snapshot_and_batch_done(PrefsFakeServer *fake)
{
	gboolean done;

	g_mutex_lock(&fake->lock);
	done = fake->config_snapshot_calls > 0 &&
	       fake->plugin_batch_calls > 0 &&
	       fake->finished_requests >= 2;
	g_mutex_unlock(&fake->lock);
	return done;
}

static void test_batched_load(void)
{
	gchar *display_name = NULL;
	gchar *log_path;
	Display *display;
	GPid xvfb = 0;
	GPid prefs = 0;
	PrefsFakeServer fake;
	const gchar *arguments[] = { PREFS_BINARY, "-s", "21", NULL };
	Window window;
	gint snapshot_keys;
	gint duplicate_keys;
	gint mouse_reads;
	gint mouse_gets;
	gint config_gets;
	gint batch_calls;
	gint snapshot_calls;

	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	log_path = g_build_filename(batch_runtime, "prefs-batch.log", NULL);
	prefs_fake_server_start(&fake, 21);
	prefs_fake_server_seed(&fake);
	test_spawn_on_display(display_name, arguments, NULL, NULL, NULL, NULL,
			      log_path, &prefs);
	window = wait_prefs_window(display);
	g_assert_cmpuint(window, !=, None);
	g_assert_true(wait_fake(&fake, snapshot_and_batch_done, 3000));
	g_mutex_lock(&fake.lock);
	snapshot_keys = fake.snapshot_key_count;
	duplicate_keys = fake.duplicate_snapshot_keys;
	mouse_reads = fake.mouse_snapshot_reads;
	mouse_gets = fake.mouse_get_calls;
	config_gets = fake.config_get_calls;
	batch_calls = fake.plugin_batch_calls;
	snapshot_calls = fake.config_snapshot_calls;
	g_mutex_unlock(&fake.lock);
	g_assert_cmpint(snapshot_calls, ==, 1);
	g_assert_cmpint(batch_calls, ==, 1);
	g_assert_cmpint(config_gets, ==, 0);
	g_assert_cmpint(duplicate_keys, ==, 0);
	g_assert_cmpint(mouse_reads, ==, 1);
	g_assert_cmpint(mouse_gets, ==, 0);
	g_assert_cmpint(snapshot_keys, >=, 28);
	send_wm_close(display, window);
	g_assert_true(child_exits(prefs));
	g_spawn_close_pid(prefs);
	g_assert_cmpuint(wait_window_gone(display, "Preferences"), ==, None);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	prefs_fake_server_stop(&fake);
	XCloseDisplay(display);
	g_free(log_path);
	g_free(display_name);
	test_terminate_child(xvfb);
}

static gboolean legacy_reads_done(PrefsFakeServer *fake)
{
	gboolean done;

	g_mutex_lock(&fake->lock);
	done = fake->config_get_calls >= 28 && fake->list_calls >= 6;
	g_mutex_unlock(&fake->lock);
	return done;
}

static void test_batched_legacy_fallback(void)
{
	gchar *display_name = NULL;
	gchar *log_path;
	Display *display;
	GPid xvfb = 0;
	GPid prefs = 0;
	PrefsFakeServer fake;
	const gchar *arguments[] = { PREFS_BINARY, "-s", "22", NULL };
	Window window;
	gint mouse_gets;
	gint snapshot_calls;
	gint batch_calls;

	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	log_path = g_build_filename(batch_runtime,
				    "prefs-legacy.log", NULL);
	prefs_fake_server_start(&fake, 22);
	prefs_fake_server_seed(&fake);
	fake.legacy_batch = TRUE;
	test_spawn_on_display(display_name, arguments, NULL, NULL, NULL, NULL,
			      log_path, &prefs);
	window = wait_prefs_window(display);
	g_assert_cmpuint(window, !=, None);
	g_assert_true(wait_fake(&fake, legacy_reads_done, 5000));
	g_mutex_lock(&fake.lock);
	mouse_gets = fake.mouse_get_calls;
	snapshot_calls = fake.config_snapshot_calls;
	batch_calls = fake.plugin_batch_calls;
	g_mutex_unlock(&fake.lock);
	g_assert_cmpint(snapshot_calls, ==, 0);
	g_assert_cmpint(batch_calls, ==, 0);
	g_assert_cmpint(mouse_gets, ==, 1);
	send_wm_close(display, window);
	g_assert_true(child_exits(prefs));
	g_spawn_close_pid(prefs);
	g_assert_cmpuint(wait_window_gone(display, "Preferences"), ==, None);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	prefs_fake_server_stop(&fake);
	XCloseDisplay(display);
	g_free(log_path);
	g_free(display_name);
	test_terminate_child(xvfb);
}

static gboolean snapshot_rejected_once(PrefsFakeServer *fake)
{
	gboolean done;

	g_mutex_lock(&fake->lock);
	done = fake->config_snapshot_calls > 0 &&
	       fake->plugin_batch_calls > 0 &&
	       fake->finished_requests >= 2;
	g_mutex_unlock(&fake->lock);
	return done;
}

static void test_batched_startup_failure(void)
{
	gchar *display_name = NULL;
	gchar *log_path;
	Display *display;
	GPid xvfb = 0;
	GPid prefs = 0;
	PrefsFakeServer fake;
	const gchar *arguments[] = { PREFS_BINARY, "-s", "23", NULL };
	Window window;
	gint config_gets;

	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	log_path = g_build_filename(batch_runtime,
				    "prefs-failure.log", NULL);
	prefs_fake_server_start(&fake, 23);
	prefs_fake_server_seed(&fake);
	prefs_fake_server_mark_missing(&fake, "playlist_font");
	test_spawn_on_display(display_name, arguments, NULL, NULL, NULL, NULL,
			      log_path, &prefs);
	window = wait_prefs_window(display);
	g_assert_cmpuint(window, !=, None);
	g_assert_true(wait_fake(&fake, snapshot_rejected_once, 3000));
	g_mutex_lock(&fake.lock);
	config_gets = fake.config_get_calls;
	g_mutex_unlock(&fake.lock);
	g_assert_cmpint(config_gets, ==, 0);
	send_wm_close(display, window);
	g_assert_true(child_exits(prefs));
	g_spawn_close_pid(prefs);
	g_assert_cmpuint(wait_window_gone(display, "Preferences"), ==, None);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	prefs_fake_server_stop(&fake);
	XCloseDisplay(display);
	g_free(log_path);
	g_free(display_name);
	test_terminate_child(xvfb);
}

void register_prefs_batch_launch_tests(const gchar *runtime_directory)
{
	batch_runtime = runtime_directory;
	g_test_add_func("/prefslaunch/batched-load",
			test_batched_load);
	g_test_add_func("/prefslaunch/batched-legacy-fallback",
			test_batched_legacy_fallback);
	g_test_add_func("/prefslaunch/batched-startup-failure",
			test_batched_startup_failure);
}
