/*
 * Two-player shared Enlarge and automatic scale tests.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include <string.h>

#include <glib.h>
#include <X11/Xlib.h>

#include "test-two-core-launch-support.h"
#include "../libxmms/xmmsctrl.h"
#include "../libxmms/ctrlproto.h"

#define ENLARGE_WAIT_ATTEMPTS 500
#define ENLARGE_WAIT_DELAY_US 20000

static const gchar enlarge_config[] =
	"[xmms]\n"
	"allow_multiple_instances=TRUE\n"
	"save_window_positions=TRUE\n"
	"snap_windows=FALSE\n"
	"skin_autoscale=FALSE\n"
	"skin_scale=1.0\n"
	"skin_enlarge=FALSE\n"
	"doublesize=FALSE\n"
	"window_scale=1\n"
	"player_visible=TRUE\nplaylist_visible=TRUE\n"
	"equalizer_visible=TRUE\n"
	"player_x=60\nplayer_y=70\n"
	"equalizer_x=60\nequalizer_y=186\n"
	"playlist_x=60\nplaylist_y=302\n"
	"playlist_width=300\nplaylist_height=232\n"
	"snap_distance=10\n"
	"[xmms.session.1]\n"
	"player_x=720\nplayer_y=380\n"
	"equalizer_x=720\nequalizer_y=496\n"
	"playlist_x=720\nplaylist_y=612\n"
	"[coverviewerxp]\n"
	"coverviewerxp_default_applied=TRUE\n";

typedef struct
{
	const gchar *title;
	gint x, y, w, h;
} ExpectedWindow;

static const ExpectedWindow secondary_windows[] = {
	{ "XMMS", 720, 380, 275, 116 },
	{ "XMMS Equalizer", 720, 496, 275, 116 },
	{ "XMMS Playlist", 720, 612, 300, 232 },
};

static gboolean find_window_box(Display *display, Window window,
				const gchar *title, const ExpectedWindow *want)
{
	Window root, parent, *children = NULL;
	guint count = 0, i;
	gboolean found = FALSE;
	gchar *name = NULL;

	if (XFetchName(display, window, &name) && name)
	{
		XWindowAttributes attrs;
		Window child;
		int x = 0, y = 0;

		if (g_strcmp0(name, title) == 0 &&
		    XGetWindowAttributes(display, window, &attrs) &&
		    attrs.map_state == IsViewable &&
		    XTranslateCoordinates(display, window,
					  DefaultRootWindow(display),
					  0, 0, &x, &y, &child) &&
		    (want->x < 0 || (x == want->x && y == want->y)) &&
		    (want->w <= 0 || (attrs.width == want->w &&
				      attrs.height == want->h)))
			found = TRUE;
		XFree(name);
	}
	if (!found && XQueryTree(display, window, &root, &parent, &children,
				 &count))
	{
		for (i = 0; i < count && !found; i++)
			found = find_window_box(display, children[i], title, want);
	}
	if (children)
		XFree(children);
	return found;
}

static gboolean has_title_size(Display *display, const gchar *title,
			       gint width, gint height)
{
	ExpectedWindow want = { title, -1, -1, width, height };

	return find_window_box(display, DefaultRootWindow(display), title,
			       &want);
}

static void wait_title_size(TwoCoreHarness *harness, const gchar *title,
			    gint width, gint height)
{
	Display *display = XOpenDisplay(harness->display_name);
	guint attempt;

	g_assert_nonnull(display);
	for (attempt = 0; attempt < ENLARGE_WAIT_ATTEMPTS; attempt++)
	{
		if (has_title_size(display, title, width, height))
			break;
		g_usleep(ENLARGE_WAIT_DELAY_US);
	}
	g_assert_true(has_title_size(display, title, width, height));
	XCloseDisplay(display);
}

static void assert_windows_keep(TwoCoreHarness *harness,
				const ExpectedWindow *windows, guint count)
{
	Display *display = XOpenDisplay(harness->display_name);
	guint attempt, i;

	g_assert_nonnull(display);
	for (attempt = 0; attempt < ENLARGE_WAIT_ATTEMPTS; attempt++)
	{
		gboolean all = TRUE;

		for (i = 0; i < count; i++)
			if (!find_window_box(display,
					     DefaultRootWindow(display),
					     windows[i].title,
					     &windows[i]))
				all = FALSE;
		if (all)
			break;
		g_usleep(ENLARGE_WAIT_DELAY_US);
	}
	for (i = 0; i < count; i++)
		g_assert_true(find_window_box(display,
					      DefaultRootWindow(display),
					      windows[i].title,
					      &windows[i]));
	XCloseDisplay(display);
}

static void apply_enlarge(gint session, const gchar *baseline,
			  const gchar *value)
{
	gchar *current = NULL;
	guint32 status = two_core_config_apply(session, "xmms", "skin_enlarge",
					       baseline, value, &current);

	g_assert_cmpuint(status, ==, XMMS_CTRL_CONFIG_APPLY_OK);
	g_free(current);
}

static void spawn_pair(TwoCoreHarness *harness, const gchar *settings,
		       GPid *primary, GPid *secondary)
{
	two_core_write_config(settings, enlarge_config);
	*primary = two_core_spawn(harness, settings);
	two_core_wait_session(0, TRUE);
	*secondary = two_core_spawn(harness, settings);
	two_core_wait_session(1, TRUE);
	assert_windows_keep(harness, secondary_windows,
			    G_N_ELEMENTS(secondary_windows));
}

static void test_enlarge_survives_peer_save_and_exit(TwoCoreHarness *harness)
{
	gchar *settings = two_core_new_settings(harness);
	GPid primary, secondary;

	spawn_pair(harness, settings, &primary, &secondary);
	apply_enlarge(0, "FALSE", "TRUE");
	two_core_wait_file_contains(settings, "config",
				    "skin_enlarge=TRUE");
	two_core_wait_config(1, "skin_enlarge", "TRUE");
	wait_title_size(harness, "XMMS", 550, 232);
	assert_windows_keep(harness, secondary_windows,
			    G_N_ELEMENTS(secondary_windows));

	two_core_config_set(1, "xmms", "snap_distance", "25");
	two_core_wait_file_contains(settings, "config", "snap_distance=25");
	two_core_wait_file_contains(settings, "config",
				    "skin_enlarge=TRUE");
	assert_windows_keep(harness, secondary_windows,
			    G_N_ELEMENTS(secondary_windows));

	two_core_quit_player(1, secondary);
	two_core_wait_session(1, FALSE);
	g_usleep(200000);
	two_core_wait_file_contains(settings, "config",
				    "skin_enlarge=TRUE");
	secondary = two_core_spawn(harness, settings);
	two_core_wait_session(1, TRUE);
	two_core_wait_config(1, "skin_enlarge", "TRUE");

	two_core_quit_player(0, primary);
	two_core_wait_session(0, FALSE);
	two_core_quit_player(1, secondary);
	two_core_wait_session(1, FALSE);
	two_core_wait_file_contains(settings, "config",
				    "skin_enlarge=TRUE");
	primary = two_core_spawn(harness, settings);
	two_core_wait_session(0, TRUE);
	wait_title_size(harness, "XMMS", 550, 232);
	two_core_quit_player(0, primary);
	two_core_wait_session(0, FALSE);
	test_remove_tree(settings);
	g_free(settings);
}

static void run_newer_peer_change(TwoCoreHarness *harness,
				  const gchar *name, gboolean quit_a_first)
{
	gchar *settings = two_core_new_settings(harness);
	GPid primary, secondary;

	(void) name;
	spawn_pair(harness, settings, &primary, &secondary);
	apply_enlarge(0, "FALSE", "TRUE");
	two_core_wait_file_contains(settings, "config",
				    "skin_enlarge=TRUE");
	two_core_wait_config(1, "skin_enlarge", "TRUE");
	wait_title_size(harness, "XMMS", 550, 232);
	assert_windows_keep(harness, secondary_windows,
			    G_N_ELEMENTS(secondary_windows));

	apply_enlarge(1, "TRUE", "FALSE");
	two_core_wait_file_contains(settings, "config",
				    "skin_enlarge=FALSE");
	two_core_wait_config(0, "skin_enlarge", "FALSE");
	two_core_wait_config(1, "skin_enlarge", "FALSE");
	assert_windows_keep(harness, secondary_windows,
			    G_N_ELEMENTS(secondary_windows));

	if (quit_a_first)
	{
		two_core_quit_player(0, primary);
		two_core_wait_session(0, FALSE);
		two_core_quit_player(1, secondary);
		two_core_wait_session(1, FALSE);
	}
	else
	{
		two_core_quit_player(1, secondary);
		two_core_wait_session(1, FALSE);
		two_core_quit_player(0, primary);
		two_core_wait_session(0, FALSE);
	}
	g_usleep(200000);
	two_core_wait_file_contains(settings, "config",
				    "skin_enlarge=FALSE");
	primary = two_core_spawn(harness, settings);
	two_core_wait_session(0, TRUE);
	wait_title_size(harness, "XMMS", 275, 116);
	two_core_wait_config(0, "skin_enlarge", "FALSE");
	two_core_quit_player(0, primary);
	two_core_wait_session(0, FALSE);
	test_remove_tree(settings);
	g_free(settings);
}

void run_two_core_enlarge_test(TwoCoreHarness *harness);
void run_two_core_enlarge_test(TwoCoreHarness *harness)
{
	test_enlarge_survives_peer_save_and_exit(harness);
	run_newer_peer_change(harness, "a-first", TRUE);
	run_newer_peer_change(harness, "b-first", FALSE);
}
