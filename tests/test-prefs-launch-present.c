#include <X11/Xlib.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "libxmms/xmmsctrl.h"
#include "libxmms/xmmsctrl_internal.h"
#include "libxmms/ctrlproto.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif
#ifndef PREFS_BINARY
#define PREFS_BINARY "../prefs/xmms-prefs"
#endif

#define PRESENT_WAIT_ATTEMPTS 500
#define PRESENT_WAIT_DELAY_US 20000

static const gchar *present_runtime;

static Window wait_present_window(Display *display, const gchar *title)
{
	return test_wait_for_window_attempts(display, title,
					     PRESENT_WAIT_ATTEMPTS);
}

static Window wait_present_window_gone(Display *display,
				       const gchar *title)
{
	return test_wait_for_window_gone_attempts(display, title,
						  PRESENT_WAIT_ATTEMPTS);
}

static gboolean present_child_exits(GPid child)
{
	return test_wait_child_exits(child);
}

static gboolean wait_file_text(const gchar *path, const gchar *needle)
{
	guint attempt;

	for (attempt = 0; attempt < PRESENT_WAIT_ATTEMPTS; attempt++)
	{
		gchar *contents = NULL;

		if (g_file_get_contents(path, &contents, NULL, NULL))
		{
			gboolean found = strstr(contents, needle) != NULL;

			g_free(contents);
			if (found)
				return TRUE;
		}
		g_usleep(PRESENT_WAIT_DELAY_US);
	}
	return FALSE;
}

static gint count_file_text(const gchar *path, const gchar *needle)
{
	gchar *contents = NULL;
	gchar *cursor;
	gint count = 0;
	gsize needle_len = strlen(needle);

	if (!g_file_get_contents(path, &contents, NULL, NULL))
		return 0;
	cursor = contents;
	while ((cursor = strstr(cursor, needle)) != NULL)
	{
		count++;
		cursor += needle_len;
	}
	g_free(contents);
	return count;
}

static void test_present_pages_and_single_spawn(void)
{
	gchar *log_path;
	gchar *trace_path;
	gchar *display_name = NULL;
	Display *display;
	GPid xvfb = 0;
	GPid core = 0;
	GPid second = 0;
	const gchar *core_arguments[] = { XMMS_BINARY, NULL };
	const gchar *vis_arguments[] = { PREFS_BINARY, "-s", "0", "--vis",
					 NULL };
	Window window;
	gint64 deadline;

	test_write_config(present_runtime,
			  "[xmms]\nplaylist_visible=FALSE\n"
			  "equalizer_visible=FALSE\n");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	log_path = g_build_filename(present_runtime, "xmms-pages.log", NULL);
	trace_path = g_build_filename(present_runtime, "xmms-pages.trace",
				      NULL);
	g_setenv("XMMS_TRACE", "1", TRUE);
	g_setenv("XMMS_TRACE_FILE", trace_path, TRUE);
	test_spawn_on_display(display_name, core_arguments, NULL, NULL, NULL,
			      NULL, log_path, &core);
	g_unsetenv("XMMS_TRACE");
	g_unsetenv("XMMS_TRACE_FILE");
	window = wait_present_window(display, "XMMS");
	g_assert_cmpuint(window, !=, None);

	xmms_remote_show_prefs_box(0);
	xmms_remote_show_prefs_box(0);
	window = wait_present_window(display, "Preferences");
	g_assert_cmpuint(window, !=, None);
	deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
	while (count_file_text(trace_path, "\"stage\":\"core.prefs-present\"") < 1 &&
	       g_get_monotonic_time() < deadline)
		g_usleep(10000);
	g_assert_cmpint(count_file_text(trace_path, "\"stage\":\"core.spawn\""),
			==, 1);
	g_assert_cmpuint(test_count_mapped_windows(
				 display, DefaultRootWindow(display),
				 "Preferences"), ==, 1);

	xmms_remote_show_about_box(0);
	g_assert_true(wait_file_text(
		trace_path,
		"\"stage\":\"prefs.present-request\",\"detail\":\"page=about\""));
	test_spawn_on_display(display_name, vis_arguments, NULL, NULL, NULL,
			      NULL, log_path, &second);
	g_assert_true(present_child_exits(second));
	g_spawn_close_pid(second);
	g_assert_true(wait_file_text(
		trace_path,
		"\"stage\":\"prefs.present-request\",\"detail\":\"page=vis\""));
	g_assert_cmpuint(test_count_mapped_windows(
				 display, DefaultRootWindow(display),
				 "Preferences"), ==, 1);

	xmms_remote_quit(0);
	g_assert_true(wait_file_text(
		trace_path, "\"stage\":\"prefs.shutdown-request\""));
	g_assert_cmpuint(wait_present_window_gone(display, "Preferences"), ==,
			 None);
	g_assert_cmpuint(wait_present_window_gone(display, "XMMS"), ==, None);
	test_terminate_child(core);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);

	XCloseDisplay(display);
	g_free(trace_path);
	g_free(log_path);
	g_free(display_name);
	test_terminate_child(xvfb);
}

static volatile sig_atomic_t legacy_show_signal;

static void legacy_show_handler(int signo)
{
	legacy_show_signal = signo;
}

static void test_legacy_show_all_fallback(void)
{
	gchar *log_path;
	gchar *display_name = NULL;
	Display *display;
	GPid xvfb = 0;
	GPid core = 0;
	const gchar *core_arguments[] = { XMMS_BINARY, NULL };
	const gchar identity[] = "preferences";
	gint fd = -1;
	ServerPktHeader hdr;
	gpointer reply = NULL;
	XmmsCtrlStatus status;
	Window window;
	guint attempt;

	test_write_config(present_runtime,
			  "[xmms]\nplaylist_visible=FALSE\n"
			  "equalizer_visible=FALSE\n");
	g_setenv("GDK_BACKEND", "x11", TRUE);
	g_assert_true(test_start_xvfb("1280x1024x24", &xvfb, &display_name));
	display = XOpenDisplay(display_name);
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	log_path = g_build_filename(present_runtime, "xmms-legacy.log", NULL);
	test_spawn_on_display(display_name, core_arguments, NULL, NULL, NULL,
			      NULL, log_path, &core);
	window = wait_present_window(display, "XMMS");
	g_assert_cmpuint(window, !=, None);
	for (attempt = 0; attempt < PRESENT_WAIT_ATTEMPTS; attempt++)
	{
		fd = xmms_connect_to_session(0);
		if (fd >= 0)
			break;
		g_usleep(PRESENT_WAIT_DELAY_US);
	}
	g_assert_cmpint(fd, >=, 0);
	g_assert_true(xmms_ctrl_send_request(fd, CMD_CLIENT_REGISTER,
					     identity, sizeof (identity)));
	g_assert_true(xmms_ctrl_recv_reply(fd, &hdr, &reply));
	g_assert_cmpuint(hdr.data_length, ==, sizeof (status));
	memcpy(&status, reply, sizeof (status));
	g_assert_cmpuint(status.ok, ==, 1);
	g_free(reply);
	legacy_show_signal = 0;
	signal(SIGUSR1, legacy_show_handler);
	xmms_remote_show_all_windows(0);
	for (attempt = 0; attempt < PRESENT_WAIT_ATTEMPTS &&
	     legacy_show_signal == 0; attempt++)
		g_usleep(PRESENT_WAIT_DELAY_US);
	g_assert_cmpint(legacy_show_signal, ==, SIGUSR1);
	g_assert_cmpuint(test_find_mapped_window(
				 display, DefaultRootWindow(display),
				 "Preferences"), ==, None);
	signal(SIGUSR1, SIG_DFL);
	close(fd);
	test_terminate_child(core);
	g_assert_cmpint(test_unexpected_x_error, ==, 0);
	XCloseDisplay(display);
	g_free(log_path);
	g_free(display_name);
	test_terminate_child(xvfb);
}

void register_prefs_present_launch_tests(const gchar *runtime_directory)
{
	present_runtime = runtime_directory;
	g_test_add_func("/prefslaunch/present-pages-single-spawn",
			test_present_pages_and_single_spawn);
	g_test_add_func("/prefslaunch/legacy-show-all",
			test_legacy_show_all_fallback);
}
