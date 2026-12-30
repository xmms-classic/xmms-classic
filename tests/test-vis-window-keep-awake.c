/*  XMMS - Cross-platform multimedia player
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 */
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <gtk/gtk.h>
#include <glib.h>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

#include "vis/vis_window.h"
#include "vis-mock-service.h"

#define WINDOW_TITLE "Keep Awake Test Window"
#define WAIT_ATTEMPTS 500
#define WAIT_DELAY_US 2000

static void assert_service_int(const gint *field, gint expected)
{
	gint actual = g_atomic_int_get(field);

	g_assert_cmpint(actual, ==, expected);
}

static GPid launch_mini_wm(void)
{
	const gchar *arguments[] = { "./mini-wm", NULL };
	GError *error = NULL;
	Display *display;
	GPid pid;
	Atom supported;
	gboolean ready = FALSE;

	g_assert_true(g_spawn_async(NULL, (gchar **) arguments, NULL,
				    G_SPAWN_DO_NOT_REAP_CHILD, NULL, NULL,
				    &pid, &error));
	g_assert_no_error(error);
	display = XOpenDisplay(NULL);
	g_assert_nonnull(display);
	supported = XInternAtom(display, "_NET_SUPPORTED", False);
	for (guint attempt = 0; attempt < WAIT_ATTEMPTS && !ready;
	     attempt++)
	{
		Atom type;
		int format;
		unsigned long count;
		unsigned long after;
		unsigned char *data = NULL;

		if (XGetWindowProperty(display,
				       DefaultRootWindow(display), supported,
				       0, 1, False, XA_ATOM, &type, &format,
				       &count, &after, &data) == Success &&
		    data)
		{
			ready = TRUE;
			XFree(data);
		}
		if (!ready)
			g_usleep(10000);
	}
	XCloseDisplay(display);
	g_assert_true(ready);
	return pid;
}

static void stop_mini_wm(GPid pid)
{
	kill(pid, SIGTERM);
	waitpid(pid, NULL, 0);
	g_spawn_close_pid(pid);
}

static GtkWindow *find_window(const gchar *title)
{
	GList *windows = gtk_window_list_toplevels();
	GtkWindow *found = NULL;
	GList *node;

	for (node = windows; node; node = node->next)
	{
		GtkWindow *window = node->data;

		if (g_strcmp0(gtk_window_get_title(window), title) == 0)
		{
			found = window;
			break;
		}
	}
	g_list_free(windows);
	return found;
}

static gboolean pump_until_condition(gboolean (*condition)(gpointer),
				     gpointer data)
{
	for (guint attempt = 0; attempt < WAIT_ATTEMPTS; attempt++)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		if (condition(data))
			return TRUE;
		g_usleep(WAIT_DELAY_US);
	}
	return FALSE;
}

static gboolean window_mapped(gpointer data)
{
	return gtk_widget_get_mapped(GTK_WIDGET(data));
}

static gboolean window_fullscreen_state(gpointer data)
{
	GtkWindow *window = data;
	gboolean expected = GPOINTER_TO_INT(g_object_get_data(
		G_OBJECT(window), "expected-fullscreen"));

	return gtk_window_is_fullscreen(window) == expected;
}

static gboolean pump_fullscreen(GtkWindow *window, gboolean expected)
{
	g_object_set_data(G_OBJECT(window), "expected-fullscreen",
			  GINT_TO_POINTER(expected));
	return pump_until_condition(window_fullscreen_state, window);
}

static gboolean mark_idle(gpointer data)
{
	gboolean *ran = data;

	*ran = TRUE;
	return G_SOURCE_REMOVE;
}

static gboolean idle_ran(gpointer data)
{
	return *(gboolean *) data;
}

static void test_fullscreen_transitions(void)
{
	VisMockService service;
	GMainLoop *loop;
	VisWindow *window;
	GtkWindow *gtk_window;
	gboolean idle_called = FALSE;

	vis_mock_service_start(&service, VIS_MOCK_PORTAL);
	if (!vis_mock_service_running(&service))
	{
		g_test_skip("could not start mock portal service");
		vis_mock_service_stop(&service);
		return;
	}
	vis_mock_service_set_response_delay(&service, 10);
	vis_mock_service_hold_response(&service, TRUE);
	g_setenv("XMMS_VIS_DISABLE_GL", "1", TRUE);
	loop = g_main_loop_new(NULL, FALSE);
	window = vis_window_new(loop, WINDOW_TITLE, 320, 240);
	vis_window_show(window);
	vis_window_request_keep_awake(window, TRUE);
	gtk_window = find_window(WINDOW_TITLE);
	g_assert_nonnull(gtk_window);
	g_assert_true(pump_until_condition(window_mapped, gtk_window));

	gtk_window_fullscreen(gtk_window);
	g_assert_true(pump_fullscreen(gtk_window, TRUE));
	g_assert_true(vis_mock_pump_int(&service.inhibit_calls, 1));

	g_idle_add(mark_idle, &idle_called);
	for (guint i = 0; i < 4; i++)
	{
		gtk_window_unfullscreen(gtk_window);
		g_assert_true(pump_fullscreen(gtk_window, FALSE));
		gtk_window_fullscreen(gtk_window);
		g_assert_true(pump_fullscreen(gtk_window, TRUE));
	}
	g_assert_true(pump_until_condition(idle_ran, &idle_called));
	assert_service_int(&service.response_sent, 0);
	assert_service_int(&service.inhibit_calls, 1);

	gtk_window_unfullscreen(gtk_window);
	g_assert_true(pump_fullscreen(gtk_window, FALSE));
	vis_mock_service_hold_response(&service, FALSE);
	g_assert_true(vis_mock_pump_int(&service.response_sent, 1));
	g_assert_true(vis_mock_pump_int(&service.close_calls, 1));
	vis_mock_pump_main(50);
	assert_service_int(&service.inhibit_calls, 1);
	assert_service_int(&service.close_calls, 1);

	vis_mock_service_hold_response(&service, TRUE);
	gtk_window_fullscreen(gtk_window);
	g_assert_true(pump_fullscreen(gtk_window, TRUE));
	g_assert_true(vis_mock_pump_int(&service.inhibit_calls, 2));
	vis_window_free(window);
	g_assert_true(vis_mock_pump_int(&service.close_calls, 2));
	vis_mock_pump_main(30);
	assert_service_int(&service.response_sent, 1);
	vis_mock_service_hold_response(&service, FALSE);
	g_assert_true(vis_mock_pump_int(&service.response_sent, 2));
	g_assert_true(vis_mock_pump_int(&service.close_calls, 3));
	vis_mock_pump_main(50);
	assert_service_int(&service.close_calls, 3);

	g_main_loop_unref(loop);
	vis_mock_service_stop(&service);
}

int main(int argc, char **argv)
{
	GTestDBus *bus;
	g_autofree gchar *dbus_daemon = NULL;
	g_autofree gchar *display_name = NULL;
	g_autofree gchar *gdk_backend = NULL;
	GPid wm_pid;
	gint result;

	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/vis-window-keep-awake/fullscreen-transitions",
			test_fullscreen_transitions);
	dbus_daemon = g_find_program_in_path("dbus-daemon");
	if (!dbus_daemon)
	{
		g_test_skip("dbus-daemon is not installed");
		return g_test_run();
	}
	display_name = g_strdup(g_getenv("DISPLAY"));
	gdk_backend = g_strdup(g_getenv("GDK_BACKEND"));
	bus = g_test_dbus_new(G_TEST_DBUS_NONE);
	g_test_dbus_up(bus);
	if (display_name)
		g_setenv("DISPLAY", display_name, TRUE);
	if (gdk_backend)
		g_setenv("GDK_BACKEND", gdk_backend, TRUE);
	{
		gboolean gtk_ready = gtk_init_check();

		g_assert_true(gtk_ready);
	}
	wm_pid = launch_mini_wm();
	result = g_test_run();
	stop_mini_wm(wm_pid);
	g_test_dbus_down(bus);
	g_clear_object(&bus);
	return result;
}
