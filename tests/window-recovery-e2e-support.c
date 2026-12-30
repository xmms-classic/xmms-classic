/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "window-recovery-e2e-support.h"
#include "../libxmms/configfile.h"
#include "../libxmms/xmmsctrl.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

gboolean wr_e2e_measure(Display *display, Window window, Box *box)
{
	XWindowAttributes attrs;
	Window root = DefaultRootWindow(display), child;
	int x, y;

	if (window == None ||
	    !XGetWindowAttributes(display, window, &attrs) ||
	    attrs.map_state != IsViewable ||
	    !XTranslateCoordinates(display, window, root, 0, 0, &x, &y,
				   &child))
		return FALSE;
	*box = (Box) { x, y, attrs.width, attrs.height };
	return box->width > 0 && box->height > 0;
}

void wr_e2e_write_config(const gchar *home, const gchar *content)
{
	gchar *dir = g_build_filename(home, ".xmms", NULL);
	gchar *path = g_build_filename(dir, "config", NULL);
	gboolean written;

	g_assert_cmpint(g_mkdir_with_parents(dir, 0700), ==, 0);
	written = g_file_set_contents(path, content, -1, NULL);
	g_assert_true(written);
	g_free(path);
	g_free(dir);
}

GPid wr_e2e_spawn_player(const gchar *home)
{
	const gchar *arguments[] = { (const gchar *) XMMS_BINARY, NULL };
	gchar **environment;
	GPid child = 0;

	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", home, TRUE);
	environment = g_environ_unsetenv(environment, "WAYLAND_DISPLAY");
	environment = g_environ_unsetenv(environment, "XMMS_SOCKET_ABSTRACT");
	environment = g_environ_unsetenv(environment, "XMMS_USER_DIR");
	environment = g_environ_unsetenv(environment, "GDK_SCALE");
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11",
				       TRUE);
	environment = g_environ_setenv(environment, "GSK_RENDERER", "cairo",
				       TRUE);
	test_spawn_with_env(arguments, environment, NULL, NULL, &child);
	g_strfreev(environment);
	return child;
}

void wr_e2e_quit_cleanly(GPid child, const gchar *phase)
{
	gint status = 0, i;
	gboolean exited = FALSE;

	if (phase)
		test_set_phase(phase);
	g_assert_true(xmms_remote_is_running(0));
	xmms_remote_quit(0);
	for (i = 0; i < 500; i++)
	{
		if (waitpid(child, &status, WNOHANG) == child)
		{
			exited = TRUE;
			break;
		}
		g_usleep(20000);
	}
	if (!exited)
		test_terminate_child_attempts(child, 100, 20000);
	g_spawn_close_pid(child);
	g_assert_true(exited);
	{
		gboolean normal = WIFEXITED(status);
		gint code = normal ? WEXITSTATUS(status) : -1;

		g_assert_true(normal);
		g_assert_cmpint(code, ==, 0);
	}
}

void wr_e2e_trigger_bring_into_view(Display *display, Window main_window)
{
	KeyCode control = XKeysymToKeycode(display, XK_Control_L);
	KeyCode shift = XKeysymToKeycode(display, XK_Shift_L);
	KeyCode b = XKeysymToKeycode(display, XK_B);

	XSetInputFocus(display, main_window, RevertToParent, CurrentTime);
	XTestFakeKeyEvent(display, control, True, CurrentTime);
	XTestFakeKeyEvent(display, shift, True, CurrentTime);
	XTestFakeKeyEvent(display, b, True, CurrentTime);
	XTestFakeKeyEvent(display, b, False, CurrentTime);
	XTestFakeKeyEvent(display, shift, False, CurrentTime);
	XTestFakeKeyEvent(display, control, False, CurrentTime);
	XSync(display, False);
	g_usleep(300000);
}

void wr_e2e_wait_settled_boxes(Display *display, const Window wins[4],
			       Box out[4])
{
	Box prev[4] = { 0 };
	gint stable = 0, attempt;

	for (attempt = 0; attempt < 500; attempt++)
	{
		Box cur[4];
		gboolean ok = TRUE;
		gint i;

		for (i = 0; i < 4; i++)
			if (!wr_e2e_measure(display, wins[i], &cur[i]))
				ok = FALSE;
		if (ok && stable > 0 &&
		    memcmp(prev, cur, sizeof (cur)) == 0)
			stable++;
		else if (ok)
			stable = 1;
		else
			stable = 0;
		memcpy(prev, cur, sizeof (cur));
		if (stable >= 8)
		{
			memcpy(out, cur, sizeof (cur));
			return;
		}
		g_usleep(20000);
	}
	g_assert_not_reached();
}
