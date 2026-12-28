#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "libxmms/ctrlproto.h"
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
	return test_wait_child_exits(child);
}

static Window wait_window_gone(Display *display, const gchar *title)
{
	return test_wait_for_window_gone_attempts(display, title,
						  BATCH_WAIT_ATTEMPTS);
}

static void send_wm_close(Display *display, Window window)
{
	test_send_wm_close(display, window);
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
	{
		guint attempt;

		for (attempt = 0; attempt < BATCH_WAIT_ATTEMPTS; attempt++)
		{
			if (test_count_mapped_windows(
				    display, DefaultRootWindow(display),
				    "Preferences") >= 2)
				break;
			g_usleep(BATCH_WAIT_DELAY_US);
		}
		g_assert_cmpuint(test_count_mapped_windows(
					 display, DefaultRootWindow(display),
					 "Preferences"), >=, 2);
	}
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

static void click_window(Display *display, Window window, gint x, gint y)
{
	Window child;
	gint root_x, root_y;

	XTranslateCoordinates(display, window,
			      DefaultRootWindow(display), x, y,
			      &root_x, &root_y, &child);
	test_fake_pointer(display, root_x, root_y);
	test_fake_button(display, 1, TRUE);
	test_fake_button(display, 1, FALSE);
	XSync(display, False);
}

static void window_size(Display *display, Window window, gint *width,
			gint *height)
{
	XWindowAttributes attributes;

	g_assert_true(XGetWindowAttributes(display, window, &attributes));
	*width = attributes.width;
	*height = attributes.height;
}

static gint snapshot_target;

static gboolean snapshot_started_target(PrefsFakeServer *fake)
{
	gboolean done;

	g_mutex_lock(&fake->lock);
	done = fake->config_snapshot_started >= snapshot_target;
	g_mutex_unlock(&fake->lock);
	return done;
}

static void test_interrupted_apply_reconciles(void)
{
	gchar *display_name = NULL;
	gchar *log_path;
	Display *display;
	GPid xvfb = 0;
	GPid prefs = 0;
	PrefsFakeServer fake;
	const gchar *arguments[] = { PREFS_BINARY, "-s", "24", NULL };
	Window window;
	gint width, height;
	gint apply_calls;
	gint changed_sets;
	gint snapshot_calls;
	gchar *value;

	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	log_path = g_build_filename(batch_runtime,
				    "prefs-interrupted.log", NULL);
	prefs_fake_server_start(&fake, 24);
	prefs_fake_server_seed(&fake);
	test_spawn_on_display(display_name, arguments, NULL, NULL, NULL, NULL,
			      log_path, &prefs);
	window = wait_prefs_window(display);
	g_assert_cmpuint(window, !=, None);
	g_assert_true(wait_fake(&fake, snapshot_and_batch_done, 3000));
	g_usleep(100000);
	click_window(display, window, 65, 262);
	g_usleep(100000);
	click_window(display, window, 231, 224);
	g_usleep(50000);
	window_size(display, window, &width, &height);
	prefs_fake_server_hold_apply_reply(&fake);
	g_mutex_lock(&fake.lock);
	snapshot_target = fake.config_snapshot_started + 1;
	g_mutex_unlock(&fake.lock);
	prefs_fake_server_hold_next(&fake, CMD_CONFIG_SNAPSHOT);
	click_window(display, window, width - 110, height - 32);
	g_assert_true(wait_fake(&fake, prefs_fake_server_apply_reply_reached,
				3000));
	g_assert_true(test_child_alive(prefs));
	click_window(display, window, 51, height - 32);
	g_assert_cmpuint(wait_window_gone(display, "Preferences"), ==, None);
	g_assert_true(wait_fake(&fake, snapshot_started_target, 3000));
	g_assert_true(test_child_alive(prefs));
	prefs_fake_server_release_hold(&fake);
	g_assert_true(child_exits(prefs));
	g_spawn_close_pid(prefs);
	g_mutex_lock(&fake.lock);
	apply_calls = fake.config_apply_calls;
	changed_sets = fake.config_changed_sets;
	snapshot_calls = fake.config_snapshot_calls;
	g_mutex_unlock(&fake.lock);
	g_assert_cmpint(apply_calls, ==, 1);
	g_assert_cmpint(changed_sets, ==, 1);
	g_assert_cmpint(snapshot_calls, ==, 2);
	value = prefs_fake_server_get_value(&fake, "smooth_title_scroll");
	g_assert_cmpstr(value, ==, "TRUE");
	g_free(value);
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
	g_test_add_func("/prefslaunch/interrupted-apply-reconcile",
			test_interrupted_apply_reconciles);
}
