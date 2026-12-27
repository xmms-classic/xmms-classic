/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef XMMS_TEST_WINDOW_REGRESSION_SUPPORT_H
#define XMMS_TEST_WINDOW_REGRESSION_SUPPORT_H

#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <signal.h>
#include <string.h>
#include <sys/prctl.h>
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
	gint x, y, width, height;
} RegBox;

enum { REG_MAIN, REG_EQ, REG_CVR, REG_PL, REG_COUNT };

static const gchar *const reg_titles[REG_COUNT] = {
	"XMMS", "XMMS Equalizer", "CoverViewerXP", "XMMS Playlist"
};

static inline gboolean reg_measure(Display *display, Window window,
				   RegBox *box)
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
	*box = (RegBox) { x, y, attrs.width, attrs.height };
	return box->width > 0 && box->height > 0;
}

static inline gboolean reg_same_box(const RegBox *a, const RegBox *b)
{
	return a->x == b->x && a->y == b->y &&
		a->width == b->width && a->height == b->height;
}

static inline gboolean reg_rects_overlap(const RegBox *a, const RegBox *b)
{
	return a->x < b->x + b->width && b->x < a->x + a->width &&
		a->y < b->y + b->height && b->y < a->y + a->height;
}

static inline gboolean reg_wait_boxes_once(Display *display,
					   const Window wins[REG_COUNT],
					   const RegBox want[REG_COUNT])
{
	gint i;

	for (i = 0; i < REG_COUNT; i++)
	{
		RegBox got;
		const gint idx = i == 0 ? REG_MAIN :
			i == 1 ? REG_EQ : i == 2 ? REG_CVR : REG_PL;

		if (!reg_measure(display, wins[idx], &got) ||
		    !reg_same_box(&got, &want[idx]))
			return FALSE;
	}
	return TRUE;
}

static inline void reg_wait_boxes(Display *display,
				  const Window wins[REG_COUNT],
				  const RegBox want[REG_COUNT])
{
	gint stable = 0, attempt;

	for (attempt = 0; attempt < 500 && stable < 4; attempt++)
	{
		stable = reg_wait_boxes_once(display, wins, want) ?
			stable + 1 : 0;
		if (stable < 4)
			g_usleep(20000);
	}
	if (stable < 4)
	{
		for (gint i = 0; i < REG_COUNT; i++)
		{
			RegBox got = { 0 };

			reg_measure(display, wins[i], &got);
			g_test_message("box %d got %d,%d %dx%d want %d,%d %dx%d",
				       i, got.x, got.y, got.width,
				       got.height, want[i].x, want[i].y,
				       want[i].width, want[i].height);
		}
		g_assert_true(reg_wait_boxes_once(display, wins, want));
	}
}

static inline void reg_wait_stable(Display *display,
				   const Window wins[REG_COUNT],
				   RegBox out[REG_COUNT])
{
	RegBox prev[REG_COUNT] = { { 0 } };
	gint stable = 0, attempt, i;

	for (attempt = 0; attempt < 500; attempt++)
	{
		RegBox cur[REG_COUNT];
		gboolean ok = TRUE;

		for (i = 0; i < REG_COUNT; i++)
			if (!reg_measure(display, wins[i], &cur[i]))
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

static inline void reg_find_windows(Display *display,
				    Window wins[REG_COUNT])
{
	gint i;

	for (i = 0; i < REG_COUNT; i++)
	{
		wins[i] = test_wait_for_window_attempts(display,
							reg_titles[i], 250);
		g_assert_cmpuint(wins[i], !=, None);
	}
}

static inline void reg_child_setup(gpointer data)
{
	(void) data;
	prctl(PR_SET_PDEATHSIG, SIGKILL);
}

static inline GPid reg_spawn(const gchar *home,
			     const gchar *display_name)
{
	const gchar *arguments[] = { (const gchar *) XMMS_BINARY, NULL };
	gchar **environment = g_get_environ();
	GPid child = 0;

	environment = g_environ_setenv(environment, "HOME", home, TRUE);
	if (display_name)
		environment = g_environ_setenv(environment, "DISPLAY",
					       display_name, TRUE);
	environment = g_environ_setenv(environment, "GDK_BACKEND", "x11",
				       TRUE);
	environment = g_environ_setenv(environment, "GSK_RENDERER", "cairo",
				       TRUE);
	environment = g_environ_unsetenv(environment, "WAYLAND_DISPLAY");
	environment = g_environ_unsetenv(environment, "XMMS_SOCKET_ABSTRACT");
	environment = g_environ_unsetenv(environment, "XMMS_USER_DIR");
	environment = g_environ_unsetenv(environment, "GDK_SCALE");
	test_spawn_with_env(arguments, environment, reg_child_setup, NULL,
			    &child);
	g_strfreev(environment);
	return child;
}

static inline void reg_quit(GPid child)
{
	gint status = 0, i;
	gboolean exited = FALSE;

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

static inline void reg_write_config(const gchar *home, const gchar *content)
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

static inline ConfigFile *reg_open_config(const gchar *home)
{
	gchar *path = g_build_filename(home, ".xmms", "config", NULL);
	ConfigFile *file = xmms_cfg_open_file(path);

	g_assert_nonnull(file);
	g_free(path);
	return file;
}

static inline gboolean reg_read_int(const gchar *home, const gchar *section,
				    const gchar *key, gint *value)
{
	ConfigFile *file = reg_open_config(home);
	gboolean found = xmms_cfg_read_int(file, (gchar *) section,
					   (gchar *) key, value);

	xmms_cfg_free(file);
	return found;
}

static inline gboolean reg_read_bool(const gchar *home, const gchar *section,
				     const gchar *key, gboolean *value)
{
	ConfigFile *file = reg_open_config(home);
	gboolean found = xmms_cfg_read_boolean(file, (gchar *) section,
					       (gchar *) key, value);

	xmms_cfg_free(file);
	return found;
}

static inline gchar *reg_read_string(const gchar *home, const gchar *section,
				     const gchar *key)
{
	ConfigFile *file = reg_open_config(home);
	gchar *value = NULL;

	if (!xmms_cfg_read_string(file, (gchar *) section, (gchar *) key,
				  &value))
		value = NULL;
	xmms_cfg_free(file);
	return value;
}

static inline void reg_assert_int(const gchar *home, const gchar *section,
				  const gchar *key, gint expected)
{
	gint value = G_MININT;

	g_assert_true(reg_read_int(home, section, key, &value));
	g_assert_cmpint(value, ==, expected);
}

static inline void reg_assert_no_int(const gchar *home, const gchar *section,
				     const gchar *key)
{
	gint value = 0;

	g_assert_false(reg_read_int(home, section, key, &value));
}

static inline void reg_assert_bool(const gchar *home, const gchar *section,
				   const gchar *key, gboolean expected)
{
	gboolean value = !expected;

	g_assert_true(reg_read_bool(home, section, key, &value));
	g_assert_cmpint(value, ==, expected);
}

static inline Display *reg_open_display(const gchar *name)
{
	Display *display = XOpenDisplay(name ? name : g_getenv("DISPLAY"));

	g_assert_nonnull(display);
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	return display;
}

#endif
