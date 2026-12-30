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

#include <X11/Xlib.h>
#include <X11/extensions/XTest.h>
#include <X11/keysym.h>
#include <glib.h>
#include <string.h>

#include "test-spawn-common.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

enum { W_MAIN, W_EQ, W_PL, W_CVR };

typedef struct
{
	gint x, y, w, h;
	gboolean viewable;
} Rect;

typedef struct
{
	Display *dpy;
	Window win[4];
	GPid player, wm;
	gchar *home, *log_path;
} Case;

static void measure(Display *dpy, Window w, Rect *r)
{
	XWindowAttributes at;
	Window child;
	int x = 0, y = 0;

	memset(r, 0, sizeof (*r));
	if (!w || !XGetWindowAttributes(dpy, w, &at))
		return;
	XTranslateCoordinates(dpy, w, DefaultRootWindow(dpy), 0, 0, &x, &y, &child);
	r->x = x;
	r->y = y;
	r->w = at.width;
	r->h = at.height;
	r->viewable = at.map_state == IsViewable;
}

static void emit_boxes(const gchar *label, const Rect r[4])
{
	g_test_message("%s M %d,%d %dx%d EQ %d,%d %dx%d PL %d,%d %dx%d CVR %d,%d %dx%d",
		       label,
		       r[0].x, r[0].y, r[0].w, r[0].h,
		       r[1].x, r[1].y, r[1].w, r[1].h,
		       r[2].x, r[2].y, r[2].w, r[2].h,
		       r[3].x, r[3].y, r[3].w, r[3].h);
}

static void find_windows(Case *c)
{
	const gchar *names[4] = { "XMMS", "XMMS Equalizer", "XMMS Playlist",
				  "CoverViewerXP" };
	gint64 deadline = g_get_monotonic_time() + 10 * G_TIME_SPAN_SECOND;
	gint i;

	for (i = 0; i < 4; i++)
	{
		while (g_get_monotonic_time() < deadline && c->win[i] == None)
		{
			c->win[i] = test_find_mapped_window(c->dpy,
							    DefaultRootWindow(c->dpy),
							    names[i]);
			if (c->win[i] == None)
				g_usleep(20000);
		}
	}
	if (c->win[W_MAIN] == None || c->win[W_EQ] == None ||
	    c->win[W_PL] == None || c->win[W_CVR] == None)
	{
		Rect got[4] = { 0 };

		for (i = 0; i < 4; i++)
			measure(c->dpy, c->win[i], &got[i]);
		emit_boxes("window timeout:", got);
	}
	g_assert_true(c->win[W_MAIN] != None && c->win[W_EQ] != None &&
		      c->win[W_PL] != None && c->win[W_CVR] != None);
}

static gchar *case_config(void)
{
	return g_strdup(
		"[xmms]\n"
		"save_window_positions=TRUE\nsnap_windows=FALSE\nsnap_distance=10\n"
		"eq_doublesize_linked=TRUE\n"
		"player_x=400\nplayer_y=300\n"
		"equalizer_x=400\nequalizer_y=532\n"
		"playlist_x=1000\nplaylist_y=1000\n"
		"playlist_width=300\nplaylist_height=232\n"
		"player_visible=TRUE\nplaylist_visible=TRUE\nequalizer_visible=TRUE\n"
		"skin_scale=2.0\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nwindow_scale=2\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\nauto_hide=FALSE\n"
		"window_x=1400\nwindow_y=500\n"
		"window_width=300\nwindow_height=232\n");
}

static void start_case(Case *c)
{
	const gchar *args[] = { XMMS_BINARY, NULL };
	gchar *cfg = case_config();
	const gchar *display = g_getenv("DISPLAY");

	memset(c, 0, sizeof (*c));
	c->dpy = XOpenDisplay(display);
	g_assert_nonnull(c->dpy);
	c->home = g_dir_make_tmp("xmms-enlarge-wm-XXXXXX", NULL);
	g_assert_nonnull(c->home);
	test_write_config(c->home, cfg);
	g_free(cfg);
	g_assert_true(test_launch_mini_wm(display, c->home, &c->wm));
	c->log_path = g_build_filename(c->home, "player.log", NULL);
	test_spawn_on_display(display, args, "GDK_SCALE", "2", "HOME", c->home,
			      c->log_path, &c->player);
	find_windows(c);
	g_usleep(1500000);
}

static void stop_case(Case *c)
{
	if (c->player)
		test_terminate_child(c->player);
	if (c->wm)
		test_terminate_child(c->wm);
	if (c->dpy)
		XCloseDisplay(c->dpy);
	test_remove_tree(c->home);
	g_free(c->home);
	g_free(c->log_path);
}

static void send_ctrl_d_to(Case *c, Window target)
{
	KeyCode ctrl, d;

	XSetInputFocus(c->dpy, target, RevertToParent, CurrentTime);
	XSync(c->dpy, False);
	ctrl = XKeysymToKeycode(c->dpy, XK_Control_L);
	d = XKeysymToKeycode(c->dpy, XK_d);
	XTestFakeKeyEvent(c->dpy, ctrl, True, CurrentTime);
	XTestFakeKeyEvent(c->dpy, d, True, CurrentTime);
	XTestFakeKeyEvent(c->dpy, d, False, CurrentTime);
	XTestFakeKeyEvent(c->dpy, ctrl, False, CurrentTime);
	XSync(c->dpy, False);
}

static void send_ctrl_d(Case *c)
{
	send_ctrl_d_to(c, c->win[W_MAIN]);
}

static void measure_all(Case *c, Rect out[4])
{
	gint i;

	for (i = 0; i < 4; i++)
	{
		if (i == W_CVR && c->win[i] == None)
			c->win[i] = test_wait_for_window_attempts(c->dpy,
								  "CoverViewerXP",
								  50);
		measure(c->dpy, c->win[i], &out[i]);
	}
}

static gint overlap_px2(const Rect *a, const Rect *b)
{
	gint ix = MIN(a->x + a->w, b->x + b->w) - MAX(a->x, b->x);
	gint iy = MIN(a->y + a->h, b->y + b->h) - MAX(a->y, b->y);

	return (ix > 0 && iy > 0) ? ix * iy : 0;
}

static gboolean entry_matches(const Rect r[4])
{
	gint s = r[W_MAIN].w >= 700 ? 3 : (r[W_MAIN].w >= 400 ? 2 : 1);

	if (s != 3)
		return FALSE;
	if (overlap_px2(&r[W_MAIN], &r[W_EQ]) || overlap_px2(&r[W_MAIN], &r[W_PL]) ||
	    overlap_px2(&r[W_MAIN], &r[W_CVR]) || overlap_px2(&r[W_EQ], &r[W_PL]))
		return FALSE;
	if (r[W_EQ].x != r[W_MAIN].x || r[W_EQ].y != r[W_MAIN].y + 116 * s)
		return FALSE;
	if (r[W_PL].x != r[W_MAIN].x || r[W_PL].y != r[W_MAIN].y + 232 * s ||
	    r[W_PL].w != 550 * s || r[W_PL].h != 232 * s)
		return FALSE;
	return r[W_CVR].x == r[W_MAIN].x + r[W_MAIN].w &&
		r[W_CVR].y == r[W_MAIN].y;
}

static gboolean same_rects(const Rect a[4], const Rect b[4])
{
	gint i;

	for (i = 0; i < 4; i++)
		if (a[i].x != b[i].x || a[i].y != b[i].y ||
		    a[i].w != b[i].w || a[i].h != b[i].h ||
		    a[i].viewable != b[i].viewable)
			return FALSE;
	return TRUE;
}

static void wait_for_boxes(Case *c, const Rect want[4])
{
	Rect got[4] = { 0 };
	gint64 deadline = g_get_monotonic_time() + 10 * G_TIME_SPAN_SECOND;
	gint stable = 0;

	while (g_get_monotonic_time() < deadline && stable < 3)
	{
		measure_all(c, got);
		stable = same_rects(got, want) ? stable + 1 : 0;
		g_usleep(20000);
	}
	if (stable < 3)
	{
		measure_all(c, got);
		g_test_message("got M %d,%d %dx%d EQ %d,%d %dx%d PL %d,%d %dx%d CVR %d,%d %dx%d",
			       got[0].x, got[0].y, got[0].w, got[0].h,
			       got[1].x, got[1].y, got[1].w, got[1].h,
			       got[2].x, got[2].y, got[2].w, got[2].h,
			       got[3].x, got[3].y, got[3].w, got[3].h);
	}
	g_assert_true(stable >= 3);
}

static Window wait_for_cover_window(Case *c)
{
	gint64 deadline = g_get_monotonic_time() + 10 * G_TIME_SPAN_SECOND;
	Window w = None;

	while (g_get_monotonic_time() < deadline)
	{
		w = test_find_mapped_window(c->dpy, DefaultRootWindow(c->dpy),
					    "CoverViewerXP");
		if (w != None)
		{
			c->win[W_CVR] = w;
			return w;
		}
		g_usleep(20000);
	}
	{
		Rect got[4] = { 0 };
		gint i;

		c->win[W_CVR] = None;
		for (i = 0; i < 4; i++)
			measure(c->dpy, c->win[i], &got[i]);
		emit_boxes("cover timeout:", got);
	}
	g_assert_true(w != None);
	return w;
}

static void wait_for_entry(Case *c, Rect out[4])
{
	gint64 deadline = g_get_monotonic_time() + 10 * G_TIME_SPAN_SECOND;
	gint stable = 0;

	memset(out, 0, 4 * sizeof (*out));
	while (g_get_monotonic_time() < deadline)
	{
		Rect next[4] = { 0 };

		measure_all(c, next);
		if (entry_matches(next) &&
		    (stable == 0 || same_rects(next, out)))
			stable++;
		else
			stable = 0;
		memcpy(out, next, sizeof (next));
		if (stable >= 3)
			return;
		g_usleep(20000);
	}
	measure_all(c, out);
	emit_boxes("entry timeout:", out);
	g_assert_true(entry_matches(out));
}

static void test_entry_docks_and_exit_restores(void)
{
	Case c;
	Rect base[4] = { 0 }, want[4] = { 0 };

	start_case(&c);
	measure_all(&c, base);
	send_ctrl_d(&c);
	wait_for_entry(&c, want);
	g_test_message("entry rects: M %d,%d %dx%d EQ %d,%d PL %d,%d CVR %d,%d",
		       want[0].x, want[0].y, want[0].w, want[0].h,
		       want[1].x, want[1].y, want[2].x, want[2].y,
		       want[3].x, want[3].y);
	g_assert_true(entry_matches(want));

	send_ctrl_d(&c);
	wait_for_boxes(&c, base);
	stop_case(&c);
}

static void test_rapid_toggles_converge(void)
{
	Case c;
	Rect got[4] = { 0 }, stable_ref[4] = { 0 };
	gint i, stable = 0;

	start_case(&c);
	for (i = 0; i < 11; i++)
	{
		send_ctrl_d(&c);
		g_usleep(35000);
	}
	for (i = 0; i < 150 && stable < 5; i++)
	{
		Rect next[4] = { 0 };
		measure_all(&c, next);
		stable = (i > 0 && same_rects(next, stable_ref)) ? stable + 1 : 0;
		memcpy(stable_ref, next, sizeof (stable_ref));
		g_usleep(20000);
	}
	measure_all(&c, got);
	g_test_message("burst end: M %d,%d %dx%d EQ %d,%d PL %d,%d CVR %d,%d",
		       got[0].x, got[0].y, got[0].w, got[0].h,
		       got[1].x, got[1].y, got[2].x, got[2].y,
		       got[3].x, got[3].y);
	g_assert_true(entry_matches(got));
	stop_case(&c);
}

static void test_ctrl_d_from_cover_window(void)
{
	Case c;
	Rect base[4] = { 0 }, entry[4] = { 0 };

	start_case(&c);
	measure_all(&c, base);
	send_ctrl_d_to(&c, wait_for_cover_window(&c));
	wait_for_entry(&c, entry);
	g_assert_true(entry_matches(entry));

	send_ctrl_d_to(&c, wait_for_cover_window(&c));
	wait_for_boxes(&c, base);
	stop_case(&c);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("WAYLAND_DISPLAY");
	g_unsetenv("XMMS_USER_DIR");
	g_test_add_func("/enlarge-wm-layout/gdk-scale2-entry-and-restore",
			test_entry_docks_and_exit_restores);
	g_test_add_func("/enlarge-wm-layout/rapid-toggles-converge",
			test_rapid_toggles_converge);
	g_test_add_func("/enlarge-wm-layout/ctrl-d-works-from-cover-window",
			test_ctrl_d_from_cover_window);
	return g_test_run();
}
