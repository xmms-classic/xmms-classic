#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "libxmms/xmmsctrl.h"
#include "libxmms/xmmsctrl_internal.h"
#include "../libxmms/ctrlproto.h"
#include "prefs-fake-server.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif
#ifndef PREFS_BINARY
#define PREFS_BINARY "../prefs/xmms-prefs"
#endif

#define PREF_WAIT_ATTEMPTS 500
#define PREF_WAIT_DELAY_US 20000

static gchar *runtime_directory;

static Window wait_for_window(Display *display, const gchar *title)
{
	return test_wait_for_window_attempts(display, title,
					     PREF_WAIT_ATTEMPTS);
}

static gboolean child_exits(GPid child)
{
	guint attempt;

	for (attempt = 0; attempt < PREF_WAIT_ATTEMPTS; attempt++)
	{
		if (!test_child_alive(child))
			return TRUE;
		g_usleep(PREF_WAIT_DELAY_US);
	}
	return FALSE;
}

static Window wait_for_window_gone(Display *display, const gchar *title)
{
	Window window = None;
	guint attempt;

	for (attempt = 0; attempt < PREF_WAIT_ATTEMPTS; attempt++)
	{
		window = test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 title);
		if (window == None)
			break;
		g_usleep(PREF_WAIT_DELAY_US);
	}
	return window;
}

static void test_preferences_client_lifecycle(void)
{
	gchar *log_path;
	gchar *display_name = NULL;
	Display *display;
	GPid xvfb = 0;
	GPid core = 0;
	GPid second = 0;
	GPid about_second = 0;
	GPid show_second = 0;
	const gchar *core_arguments[] = { XMMS_BINARY, NULL };
	const gchar *prefs_arguments[] = { PREFS_BINARY, "-s", "0", NULL };
	const gchar *about_arguments[] = { PREFS_BINARY, "-s", "0", "--about",
					   NULL };
	const gchar *show_skinned_arguments[] = {
		XMMS_BINARY, "--show-skinned-windows", NULL
	};
	Window window;
	Window prefs_window;

	test_write_config(runtime_directory,
			  "[xmms]\nplaylist_visible=FALSE\n"
			  "equalizer_visible=FALSE\n");
	g_setenv("GDK_BACKEND", "x11", TRUE);

	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);

	log_path = g_build_filename(runtime_directory, "xmms.log", NULL);
	test_spawn_on_display(display_name, core_arguments, NULL, NULL, NULL,
			      NULL, log_path, &core);
	window = wait_for_window(display, "XMMS");
	g_assert_cmpuint(window, !=, None);
	g_assert_cmpuint(test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 "XMMS Playlist"), ==, None);
	g_assert_cmpuint(test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 "XMMS Equalizer"), ==, None);
	xmms_remote_show_prefs_box(0);
	prefs_window = wait_for_window(display, "Preferences");
	g_assert_cmpuint(prefs_window, !=, None);

	test_spawn_on_display(display_name, prefs_arguments, NULL, NULL, NULL,
			      NULL, log_path, &second);
	g_assert_true(child_exits(second));
	g_spawn_close_pid(second);

	xmms_remote_show_about_box(0);
	window = wait_for_window(display, "Preferences");
	g_assert_cmpuint(window, !=, None);

	test_spawn_on_display(display_name, about_arguments, NULL, NULL, NULL,
			      NULL, log_path, &about_second);
	g_assert_true(child_exits(about_second));
	g_spawn_close_pid(about_second);

	test_spawn_on_display(display_name, show_skinned_arguments, NULL, NULL,
			      NULL, NULL, log_path, &show_second);
	g_assert_true(child_exits(show_second));
	g_spawn_close_pid(show_second);
	window = wait_for_window(display, "XMMS Playlist");
	g_assert_cmpuint(window, !=, None);
	window = wait_for_window(display, "XMMS Equalizer");
	g_assert_cmpuint(window, !=, None);

	XUnmapWindow(display, prefs_window);
	XSync(display, False);
	g_assert_cmpuint(test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 "Preferences"), ==, None);
	xmms_remote_show_all_windows(0);
	window = wait_for_window(display, "Preferences");
	g_assert_cmpuint(window, !=, None);

	test_terminate_child(core);
	window = wait_for_window_gone(display, "Preferences");
	g_assert_cmpuint(window, ==, None);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);

	XCloseDisplay(display);
	g_free(log_path);
	g_free(display_name);
	test_terminate_child(xvfb);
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

static gboolean config_snapshot_started(PrefsFakeServer *fake)
{
	gboolean started;

	g_mutex_lock(&fake->lock);
	started = fake->config_snapshot_started > 0;
	g_mutex_unlock(&fake->lock);
	return started;
}

static gint config_get_calls(PrefsFakeServer *fake)
{
	gint calls;

	g_mutex_lock(&fake->lock);
	calls = fake->config_get_calls;
	g_mutex_unlock(&fake->lock);
	return calls;
}

static void test_slow_peer_window_and_close(void)
{
	gchar *display_name = NULL;
	gchar *log_path;
	Display *display;
	GPid xvfb = 0;
	GPid prefs = 0;
	PrefsFakeServer fake;
	const gchar *arguments[] = { PREFS_BINARY, "-s", "1", NULL };
	Window window;
	gint64 deadline;

	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	log_path = g_build_filename(runtime_directory, "prefs-slow.log", NULL);
	prefs_fake_server_start(&fake, 1);
	prefs_fake_server_seed(&fake);
	prefs_fake_server_set_delay(&fake, CMD_CONFIG_SNAPSHOT, 1800);
	test_spawn_on_display(display_name, arguments, NULL, NULL, NULL, NULL,
			      log_path, &prefs);
	deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
	while (!config_snapshot_started(&fake) &&
	       g_get_monotonic_time() < deadline)
		g_usleep(5000);
	g_assert_true(config_snapshot_started(&fake));
	window = wait_for_window(display, "Preferences");
	g_assert_cmpuint(window, !=, None);
	g_assert_cmpint(config_get_calls(&fake), ==, 0);
	g_assert_true(test_child_alive(prefs));
	send_wm_close(display, window);
	g_assert_true(child_exits(prefs));
	g_spawn_close_pid(prefs);
	g_assert_cmpuint(wait_for_window_gone(display, "Preferences"), ==,
			 None);
	g_assert_cmpint(config_get_calls(&fake), ==, 0);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	prefs_fake_server_stop(&fake);
	XCloseDisplay(display);
	g_free(log_path);
	g_free(display_name);
	test_terminate_child(xvfb);
}

static GByteArray *config_request_payload(const gchar *section,
					  const gchar *key,
					  const gchar *value)
{
	GByteArray *payload = g_byte_array_new();

	g_byte_array_append(payload, (const guint8 *) section,
			    strlen(section) + 1);
	g_byte_array_append(payload, (const guint8 *) key, strlen(key) + 1);
	if (value)
		g_byte_array_append(payload, (const guint8 *) value,
				    strlen(value) + 1);
	return payload;
}

static void set_config(const gchar *section, const gchar *key,
		       const gchar *value)
{
	GByteArray *payload = config_request_payload(section, key, value);
	gpointer reply = NULL;
	guint32 length = 0;

	g_assert_true(xmms_ctrl_client_request(0, CMD_CONFIG_SET, payload->data,
					       payload->len, &reply,
					       &length));
	g_assert_nonnull(reply);
	g_assert_cmpuint(length, ==, sizeof (XmmsCtrlStatus));
	g_assert_cmpuint(((XmmsCtrlStatus *) reply)->ok, ==, 1);
	g_free(reply);
	g_byte_array_free(payload, TRUE);
}

static gchar *get_config(const gchar *section, const gchar *key)
{
	GByteArray *payload = config_request_payload(section, key, NULL);
	gpointer reply = NULL;
	guint32 length = 0;
	XmmsCtrlConfigReply *status;
	gchar *value;

	g_assert_true(xmms_ctrl_client_request(0, CMD_CONFIG_GET, payload->data,
					       payload->len, &reply,
					       &length));
	g_assert_nonnull(reply);
	g_assert_cmpuint(length, >, sizeof (XmmsCtrlConfigReply));
	status = reply;
	g_assert_cmpuint(status->found, ==, 1);
	value = g_strdup((const gchar *) reply +
			 sizeof (XmmsCtrlConfigReply));
	g_free(reply);
	g_byte_array_free(payload, TRUE);
	return value;
}

static void send_key_to_window(Display *display, Window window,
			       KeySym keysym)
{
	KeyCode code = XKeysymToKeycode(display, keysym);

	g_assert_cmpuint(code, !=, 0);
	XSetInputFocus(display, window, RevertToParent, CurrentTime);
	XSync(display, False);
	g_usleep(50000);
	g_assert_true(XTestFakeKeyEvent(display, code, True, CurrentTime));
	g_assert_true(XTestFakeKeyEvent(display, code, False, CurrentTime));
	XSync(display, False);
}

static gboolean wait_for_file_text(const gchar *path, const gchar *needle)
{
	guint attempt;

	for (attempt = 0; attempt < PREF_WAIT_ATTEMPTS; attempt++)
	{
		gchar *contents = NULL;

		if (g_file_get_contents(path, &contents, NULL, NULL))
		{
			gboolean found = strstr(contents, needle) != NULL;

			g_free(contents);
			if (found)
				return TRUE;
		}
		g_usleep(PREF_WAIT_DELAY_US);
	}
	return FALSE;
}

static void test_failed_save_recovery(void)
{
	gchar *log_path;
	gchar *display_name = NULL;
	gchar *config_path;
	Display *display;
	GPid xvfb = 0;
	GPid core = 0;
	const gchar *core_arguments[] = { XMMS_BINARY, NULL };
	Window window;
	Window error_window;
	guint attempt;
	gboolean pinged = FALSE;
	gchar *value;

	test_write_config(runtime_directory,
			  "[xmms]\nplaylist_visible=FALSE\n"
			  "equalizer_visible=FALSE\n");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	log_path = g_build_filename(runtime_directory, "xmms-recovery.log",
				    NULL);
	test_spawn_on_display(display_name, core_arguments, NULL, NULL, NULL,
			      NULL, log_path, &core);
	window = wait_for_window(display, "XMMS");
	g_assert_cmpuint(window, !=, None);
	for (attempt = 0; attempt < PREF_WAIT_ATTEMPTS && !pinged; attempt++)
	{
		pinged = xmms_remote_get_version(0) > 0;
		if (!pinged)
			g_usleep(PREF_WAIT_DELAY_US);
	}
	g_assert_true(pinged);
	g_usleep(300000);

	config_path = g_build_filename(runtime_directory, ".xmms", "config",
				       NULL);
	g_assert_cmpint(g_remove(config_path), ==, 0);
	g_assert_cmpint(g_mkdir(config_path, 0700), ==, 0);

	xmms_remote_show_prefs_box(0);
	window = wait_for_window(display, "Preferences");
	g_assert_cmpuint(window, !=, None);
	send_wm_close(display, window);
	g_assert_cmpuint(wait_for_window_gone(display, "Preferences"), ==,
			 None);
	set_config("xmms", "dim_titlebar", "FALSE");
	value = get_config("xmms", "dim_titlebar");
	g_assert_cmpstr(value, ==, "FALSE");
	g_free(value);

	error_window = wait_for_window(display, "Unable to save configuration");
	g_assert_cmpuint(error_window, !=, None);
	g_assert_cmpuint(test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 "Preferences"), ==, None);

	set_config("xmms", "playlist_font", "recovery-font");
	value = get_config("xmms", "playlist_font");
	g_assert_cmpstr(value, ==, "recovery-font");
	g_free(value);

	g_assert_cmpint(g_rmdir(config_path), ==, 0);
	error_window = test_find_mapped_window(display,
					       DefaultRootWindow(display),
					       "Unable to save configuration");
	if (error_window != None)
		send_key_to_window(display, error_window, XK_Return);
	window = wait_for_window_gone(display, "Unable to save configuration");
	g_assert_cmpuint(window, ==, None);
	g_assert_true(wait_for_file_text(config_path,
					 "playlist_font=recovery-font"));
	g_assert_true(wait_for_file_text(config_path, "dim_titlebar=FALSE"));
	g_assert_cmpuint(test_find_mapped_window(display,
						 DefaultRootWindow(display),
						 "Unable to save configuration"),
			 ==, None);

	test_terminate_child(core);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	g_free(config_path);
	g_free(log_path);
	g_free(display_name);
	test_terminate_child(xvfb);
}

void register_prefs_batch_launch_tests(const gchar *runtime_directory);

int main(int argc, char **argv)
{
	gchar template[] = "/tmp/xmms-prefs-launch-XXXXXX";

	runtime_directory = mkdtemp(template);
	g_assert_nonnull(runtime_directory);
	runtime_directory = g_strdup(runtime_directory);
	g_setenv("HOME", runtime_directory, TRUE);
	g_setenv("TMPDIR", runtime_directory, TRUE);
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/prefslaunch/lifecycle",
			test_preferences_client_lifecycle);
	g_test_add_func("/prefslaunch/slow-peer",
			test_slow_peer_window_and_close);
	g_test_add_func("/prefslaunch/failed-save-recovery",
			test_failed_save_recovery);
	register_prefs_batch_launch_tests(runtime_directory);
	{
		gint result = g_test_run();

		test_remove_tree(runtime_directory);
		g_free(runtime_directory);
		return result;
	}
}
