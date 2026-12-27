/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 The XMMS Classic Authors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

#ifndef XMMS_TEST_PLACEMENT_CANCEL_SUPPORT_H
#define XMMS_TEST_PLACEMENT_CANCEL_SUPPORT_H

#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>
#include <glib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "test-spawn-common.h"
#include "../libxmms/configfile.h"
#include "../libxmms/xmmsctrl.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

typedef struct
{
	gint x, y, w, h;
} Box;

enum { MAIN_IDX, EQ_IDX, CVR_IDX, PL_IDX };

static const gchar *const window_titles[4] = {
	"XMMS", "XMMS Equalizer", "CoverViewerXP", "XMMS Playlist"
};

static Display *open_display(void)
{
	Display *display = NULL;
	guint attempt;

	for (attempt = 0; attempt < 50 && !display; attempt++)
	{
		display = XOpenDisplay(g_getenv("DISPLAY"));
		if (!display)
			g_usleep(20000);
	}
	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	return display;
}

static gboolean measure(Display *d, Window w, Box *box)
{
	XWindowAttributes attrs;
	Window root = DefaultRootWindow(d), child;
	int x, y;

	if (w == None || !XGetWindowAttributes(d, w, &attrs) ||
	    attrs.map_state != IsViewable ||
	    !XTranslateCoordinates(d, w, root, 0, 0, &x, &y, &child))
		return FALSE;
	*box = (Box) { x, y, attrs.width, attrs.height };
	return box->w > 0 && box->h > 0;
}

static gboolean same_box(const Box *a, const Box *b)
{
	return a->x == b->x && a->y == b->y &&
		a->w == b->w && a->h == b->h;
}

static void assert_box(Display *d, Window w, const Box *want, const gchar *what)
{
	Box got;
	gboolean measured = measure(d, w, &got);
	gboolean same = measured && same_box(&got, want);

	if (!same)
		g_test_message("%s got %d,%d %dx%d want %d,%d %dx%d",
			       what, got.x, got.y, got.w, got.h,
			       want->x, want->y, want->w, want->h);
	g_assert_true(same);
}

static void find_windows(Display *d, Window wins[4])
{
	guint attempt, i;

	memset(wins, 0, sizeof (Window) * 4);
	for (attempt = 0; attempt < 2500; attempt++)
	{
		gboolean all = TRUE;

		for (i = 0; i < 4; i++)
		{
			if (wins[i] == None)
				wins[i] = test_find_mapped_window(
					d, DefaultRootWindow(d), window_titles[i]);
			if (wins[i] == None)
				all = FALSE;
		}
		if (all)
			return;
		g_usleep(1000);
	}
	g_assert_not_reached();
}

static void wait_stable(Display *d, Window w, Box *out)
{
	Box prev = { 0 };
	guint stable = 0, attempt;

	for (attempt = 0; attempt < 500; attempt++)
	{
		Box cur;

		if (measure(d, w, &cur) && stable > 0 && same_box(&cur, &prev))
			stable++;
		else if (measure(d, w, &cur))
		{
			prev = cur;
			stable = 1;
		}
		else
			stable = 0;
		if (stable >= 4)
		{
			*out = cur;
			return;
		}
		g_usleep(5000);
	}
	g_assert_not_reached();
}

static void motion(Display *d, gint x, gint y)
{
	XTestFakeMotionEvent(d, -1, x, y, CurrentTime);
	XSync(d, False);
}

static void button(Display *d, gboolean press)
{
	XTestFakeButtonEvent(d, 1, press, CurrentTime);
	XSync(d, False);
}

static void click_at(Display *d, gint x, gint y)
{
	motion(d, x, y);
	button(d, TRUE);
	button(d, FALSE);
}

static void send_ctrl_d(Display *d, Window w)
{
	KeyCode control = XKeysymToKeycode(d, XK_Control_L);
	KeyCode key = XKeysymToKeycode(d, XK_d);

	XSetInputFocus(d, w, RevertToParent, CurrentTime);
	XTestFakeKeyEvent(d, control, True, CurrentTime);
	XTestFakeKeyEvent(d, key, True, CurrentTime);
	XTestFakeKeyEvent(d, key, False, CurrentTime);
	XTestFakeKeyEvent(d, control, False, CurrentTime);
	XSync(d, False);
}

static void write_user_config(const gchar *dir, const gchar *content)
{
	gchar *path = g_build_filename(dir, "config", NULL);
	gboolean ok;

	g_assert_cmpint(g_mkdir_with_parents(dir, 0700), ==, 0);
	ok = g_file_set_contents(path, content, -1, NULL);
	g_assert_true(ok);
	g_free(path);
}

static GPid spawn_player(const gchar *root, const gchar *user_dir)
{
	const gchar *arguments[] = { (const gchar *) XMMS_BINARY, NULL };
	gchar *home = g_build_filename(root, "home", NULL);
	gchar **environment;
	GPid child = 0;

	g_assert_cmpint(g_mkdir_with_parents(home, 0700), ==, 0);
	environment = g_get_environ();
	environment = g_environ_setenv(environment, "HOME", home, TRUE);
	if (user_dir)
		environment = g_environ_setenv(environment, "XMMS_USER_DIR",
					       user_dir, TRUE);
	else
		environment = g_environ_unsetenv(environment, "XMMS_USER_DIR");
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11",
				       TRUE);
	environment = g_environ_setenv(environment, "GSK_RENDERER", "cairo",
				       TRUE);
	environment = g_environ_unsetenv(environment, "WAYLAND_DISPLAY");
	environment = g_environ_unsetenv(environment, "XMMS_SOCKET_ABSTRACT");
	test_spawn_with_env(arguments, environment, NULL, NULL, &child);
	g_strfreev(environment);
	g_free(home);
	return child;
}

static void quit_cleanly(GPid child)
{
	gint status = 0;
	gboolean exited = FALSE;
	guint i;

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

static gchar *upgrade_config(void)
{
	return g_strdup(
		"[xmms]\n"
		"save_window_positions=TRUE\n"
		"window_scale=1\ndoublesize=FALSE\n"
		"skin_autoscale=FALSE\nskin_enlarge=FALSE\nskin_scale=1.0\n"
		"snap_windows=FALSE\n"
		"player_visible=TRUE\nplayer_x=450\nplayer_y=90\n"
		"equalizer_visible=TRUE\nequalizer_x=450\nequalizer_y=206\n"
		"playlist_visible=TRUE\nplaylist_x=450\nplaylist_y=322\n"
		"playlist_width=550\nplaylist_height=232\n"
		"[coverviewerxp]\ncoverviewerxp_default_applied=FALSE\n");
}

static gboolean read_cvr_dim(ConfigFile *file, const gchar *key, gint *value)
{
	return xmms_cfg_read_int(file, "coverviewerxp", (gchar *) key, value);
}

#endif
