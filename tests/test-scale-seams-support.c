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
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <glib.h>
#include <string.h>

#include "test-scale-seams-support.h"
#include "test-spawn-common.h"

#ifndef XMMS_BINARY
#define XMMS_BINARY "../xmms/xmms-classic"
#endif

void measure_window(Display *display, Window window, Box *box)
{
	XWindowAttributes attrs;
	Window child;
	int x, y;

	memset(box, 0, sizeof (*box));
	if (window == None ||
	    !XGetWindowAttributes(display, window, &attrs))
		return;
	if (XTranslateCoordinates(display, window, DefaultRootWindow(display),
				  0, 0, &x, &y, &child))
	{
		box->x = x;
		box->y = y;
	}
	box->width = attrs.width;
	box->height = attrs.height;
	box->viewable = attrs.map_state == IsViewable;
}

static gboolean same_box(const Box *a, const Box *b)
{
	return a->x == b->x && a->y == b->y &&
		a->width == b->width && a->height == b->height &&
		a->viewable == b->viewable;
}

static void measure_all(Fixture *f, Box out[4])
{
	gint i;

	for (i = 0; i < 4; i++)
		measure_window(f->display, f->wins[i], &out[i]);
}

void assert_boxes(Fixture *f, const Box want[4])
{
	Box got[4];
	gint i;

	measure_all(f, got);
	for (i = 0; i < 4; i++)
	{
		if (i == CVR_BOX && want[i].viewable && f->wins[i] == None)
			f->wins[i] = test_wait_for_window_attempts(
				f->display, "CoverViewerXP", 250);
		measure_window(f->display, f->wins[i], &got[i]);
		if (!same_box(&got[i], &want[i]))
			g_test_message("box %d got %d,%d %dx%d view=%d "
				       "want %d,%d %dx%d view=%d",
				       i, got[i].x, got[i].y, got[i].width,
				       got[i].height, got[i].viewable,
				       want[i].x, want[i].y, want[i].width,
				       want[i].height, want[i].viewable);
		g_assert_true(same_box(&got[i], &want[i]));
	}
}

static gboolean wait_boxes_once(Fixture *f, const Box want[4])
{
	Box got[4];
	gint i;

	for (i = 0; i < 4; i++)
	{
		if (i == CVR_BOX && want[i].viewable && f->wins[i] == None)
			f->wins[i] = test_find_mapped_window(
				f->display, DefaultRootWindow(f->display),
				"CoverViewerXP");
		measure_window(f->display, f->wins[i], &got[i]);
		if (!same_box(&got[i], &want[i]))
			return FALSE;
	}
	return TRUE;
}

void wait_boxes(Fixture *f, const Box want[4])
{
	gint stable = 0, attempt;

	for (attempt = 0; attempt < 250 && stable < 3; attempt++)
	{
		if (wait_boxes_once(f, want))
			stable++;
		else
			stable = 0;
		if (stable < 3)
			g_usleep(20000);
	}
	if (stable < 3)
		assert_boxes(f, want);
}

static gint layout_playlist_skin_w(const Layout *l)
{
	if (l->playlist_skin_w > 0)
		return l->playlist_skin_w;
	return l->cover_enabled ? 275 + l->cover_w : 275;
}

void expected_layout(const Layout *l, gint scale, Box out[4])
{
	gint stack_x = l->ox, cover_x = 0;
	gint playlist_w = layout_playlist_skin_w(l);
	gint top_h = 116 * scale;

	if (l->cover_enabled)
	{
		if (l->cover_right)
			cover_x = l->ox + 275 * scale + l->cover_gap;
		else
		{
			cover_x = l->ox;
			stack_x = l->ox + l->cover_w * scale;
		}
	}
	memset(out, 0, sizeof (Box) * 4);
	out[MAIN_BOX] = (Box) { stack_x, l->main_top ? l->oy :
			       l->oy + top_h, 275 * scale, 116 * scale, TRUE };
	out[EQ_BOX] = (Box) { stack_x, l->main_top ? l->oy + top_h :
			     l->oy, 275 * scale, 116 * scale, TRUE };
	out[PL_BOX] = (Box) { l->ox, l->oy + 232 * scale,
			     playlist_w * scale, 232 * scale, TRUE };
	if (l->cover_enabled)
		out[CVR_BOX] = (Box) { cover_x, l->oy,
				       l->cover_w * scale, l->cover_h * scale,
				       TRUE };
}

void expected_enlarged_default(gint scale, gboolean eq_linked,
			       gboolean pl_shaded, Box out[4])
{
	gint s = scale > 0 ? scale : 1;
	gint eq_s = eq_linked ? s : 1;
	gint x = (2560 - 550 * s) / 2;
	gint y = (1440 - 464 * s) / 2;

	memset(out, 0, sizeof (Box) * 4);
	out[MAIN_BOX] = (Box) { x, y, 275 * s, 116 * s, TRUE };
	out[EQ_BOX] = (Box) { x, y + 116 * s, 275 * eq_s, 116 * eq_s, TRUE };
	out[CVR_BOX] = (Box) { x + 275 * s, y, 275 * s, 232 * s, TRUE };
	out[PL_BOX] = (Box) {
		x, y + 232 * s, 550 * s, (pl_shaded ? 14 : 232) * s, TRUE
	};
}

gchar *layout_config(const Layout *l)
{
	Box r[4];
	GString *s = g_string_new(NULL);

	expected_layout(l, l->scale, r);
	g_string_append_printf(s,
		"[xmms]\n"
		"save_window_positions=TRUE\n"
		"snap_windows=%s\n"
		"snap_distance=10\n"
		"eq_doublesize_linked=%s\n"
		"player_x=%d\nplayer_y=%d\n"
		"equalizer_x=%d\nequalizer_y=%d\n"
		"playlist_x=%d\nplaylist_y=%d\n"
		"playlist_width=%d\nplaylist_height=232\n"
		"player_visible=TRUE\nplaylist_visible=TRUE\n"
		"equalizer_visible=TRUE\n"
		"player_shaded=%s\n"
		"skin_scale=%d.0\nskin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\nwindow_scale=%d\n",
		l->snap ? "TRUE" : "FALSE",
		l->eq_linked ? "TRUE" : "FALSE",
		r[MAIN_BOX].x, r[MAIN_BOX].y, r[EQ_BOX].x, r[EQ_BOX].y,
		r[PL_BOX].x, r[PL_BOX].y, r[PL_BOX].width / l->scale,
		l->player_shaded ? "TRUE" : "FALSE", l->scale, l->scale);
	if (l->cover_enabled)
		g_string_append_printf(s,
			"enabled_gplugins=libcoverviewerxp.so\n"
			"[coverviewerxp]\n"
			"coverviewerxp_default_applied=TRUE\n"
			"auto_hide=%s\n"
			"window_x=%d\nwindow_y=%d\n"
			"window_width=%d\nwindow_height=%d\n",
			l->auto_hide ? "TRUE" : "FALSE",
			r[CVR_BOX].x, r[CVR_BOX].y,
			l->cover_w, l->cover_h);
	return g_string_free(s, FALSE);
}

gchar *shaded_config(void)
{
	return g_strdup(
		"[xmms]\n"
		"save_window_positions=TRUE\nsnap_windows=TRUE\nsnap_distance=10\n"
		"player_x=40\nplayer_y=40\n"
		"equalizer_x=40\nequalizer_y=54\n"
		"playlist_x=40\nplaylist_y=170\n"
		"playlist_width=300\nplaylist_height=232\n"
		"player_visible=TRUE\nplaylist_visible=TRUE\nequalizer_visible=TRUE\n"
		"player_shaded=TRUE\n"
		"skin_scale=1.0\nskin_autoscale=FALSE\nskin_enlarge=FALSE\n"
		"window_scale=1\n");
}

gchar *unlinked_config(void)
{
	return g_strdup(
		"[xmms]\n"
		"save_window_positions=TRUE\nsnap_windows=TRUE\nsnap_distance=10\n"
		"eq_doublesize_linked=FALSE\n"
		"player_x=40\nplayer_y=40\n"
		"equalizer_x=40\nequalizer_y=156\n"
		"playlist_x=40\nplaylist_y=272\n"
		"playlist_width=300\nplaylist_height=232\n"
		"player_visible=TRUE\nplaylist_visible=TRUE\nequalizer_visible=TRUE\n"
		"skin_scale=1.0\nskin_autoscale=FALSE\nskin_enlarge=FALSE\n"
		"window_scale=1\n");
}

static void spawn_fixture(Fixture *f, gboolean cover)
{
	const gchar *arguments[] = { XMMS_BINARY, NULL };

	f->display = XOpenDisplay(f->display_name);
	g_assert_nonnull(f->display);
	XSetErrorHandler(test_record_x_error);
	test_reset_x_error();
	f->log_path = g_build_filename(f->runtime_dir, "xmms.log", NULL);
	test_spawn_on_display(f->display_name, arguments,
			      "HOME", f->runtime_dir,
			      "TMPDIR", f->runtime_dir,
			      f->log_path, &f->child);
	f->wins[MAIN_BOX] = test_wait_for_window(f->display, "XMMS");
	f->wins[EQ_BOX] = test_wait_for_window(f->display,
					       "XMMS Equalizer");
	f->wins[PL_BOX] = test_wait_for_window(f->display,
					       "XMMS Playlist");
	if (cover)
		f->wins[CVR_BOX] = test_wait_for_window(f->display,
							"CoverViewerXP");
	g_assert_cmpuint(f->wins[MAIN_BOX], !=, None);
	g_assert_cmpuint(f->wins[EQ_BOX], !=, None);
	g_assert_cmpuint(f->wins[PL_BOX], !=, None);
}

void start_fixture(Fixture *f, const gchar *config, gboolean cover)
{
	GError *error = NULL;

	memset(f, 0, sizeof (*f));
	f->display_name = g_strdup(g_getenv("DISPLAY"));
	g_assert_nonnull(f->display_name);
	f->runtime_dir = g_dir_make_tmp("xmms-scale-seams-XXXXXX", &error);
	g_assert_no_error(error);
	test_write_config(f->runtime_dir, config);
	spawn_fixture(f, cover);
}

void start_fresh_fixture(Fixture *f, gboolean cover)
{
	GError *error = NULL;

	memset(f, 0, sizeof (*f));
	f->display_name = g_strdup(g_getenv("DISPLAY"));
	g_assert_nonnull(f->display_name);
	f->runtime_dir = g_dir_make_tmp("xmms-scale-seams-XXXXXX", &error);
	g_assert_no_error(error);
	spawn_fixture(f, cover);
}

void restart_fixture(Fixture *f, gboolean cover)
{
	f->child = 0;
	f->wins[MAIN_BOX] = None;
	f->wins[EQ_BOX] = None;
	f->wins[PL_BOX] = None;
	f->wins[CVR_BOX] = None;
	f->log_path = NULL;
	spawn_fixture(f, cover);
}

void quit_fixture(Fixture *f)
{
	Box main_box;

	measure_window(f->display, f->wins[MAIN_BOX], &main_box);
	click_main_button(f, &main_box, 268, 7);
	g_assert_true(test_wait_child_exits(f->child));
	g_spawn_close_pid(f->child);
	f->child = 0;
	XCloseDisplay(f->display);
	f->display = NULL;
	g_free(f->log_path);
	f->log_path = NULL;
}

void stop_fixture(Fixture *f)
{
	if (f->child)
		test_terminate_child(f->child);
	if (f->display)
		XCloseDisplay(f->display);
	test_remove_tree(f->runtime_dir);
	g_free(f->log_path);
	g_free(f->runtime_dir);
	g_free(f->display_name);
}

static void send_ctrl_d(Display *display, Window window)
{
	KeyCode control, d;

	XSetInputFocus(display, window, RevertToParent, CurrentTime);
	control = XKeysymToKeycode(display, XK_Control_L);
	d = XKeysymToKeycode(display, XK_d);
	XTestFakeKeyEvent(display, control, True, CurrentTime);
	XTestFakeKeyEvent(display, d, True, CurrentTime);
	XTestFakeKeyEvent(display, d, False, CurrentTime);
	XTestFakeKeyEvent(display, control, False, CurrentTime);
	XSync(display, False);
}

void send_scale_toggle_key(Fixture *f)
{
	send_ctrl_d(f->display, f->wins[MAIN_BOX]);
}

void toggle_scale(Fixture *f, const Box want[4])
{
	send_scale_toggle_key(f);
	wait_boxes(f, want);
}

void click_main_button(Fixture *f, const Box *main_box,
		       gint logical_x, gint logical_y)
{
	gint scale = main_box->width / 275;

	test_fake_pointer(f->display, main_box->x + logical_x * scale,
			  main_box->y + logical_y * scale);
	test_fake_button(f->display, 1, TRUE);
	test_fake_button(f->display, 1, FALSE);
	XFlush(f->display);
}

void run_control_helper(Fixture *f, const gchar *wav_path)
{
	gchar *arguments[] = { (gchar *) XMMS_BINARY, "-e",
			       (gchar *) wav_path, NULL };
	gchar **env = g_get_environ();
	GError *error = NULL;
	gint status = 0;

	env = g_environ_setenv(env, "DISPLAY", f->display_name, TRUE);
	env = g_environ_setenv(env, "HOME", f->runtime_dir, TRUE);
	env = g_environ_setenv(env, "TMPDIR", f->runtime_dir, TRUE);
	env = g_environ_setenv(env, "GDK_BACKEND", "x11", TRUE);
	env = g_environ_setenv(env, "GSK_RENDERER", "cairo", TRUE);
	env = g_environ_unsetenv(env, "WAYLAND_DISPLAY");
	env = g_environ_unsetenv(env, "XMMS_SOCKET_ABSTRACT");
	g_assert_true(g_spawn_sync(NULL, arguments, env, G_SPAWN_SEARCH_PATH,
				   NULL, NULL, NULL, NULL, &status, &error));
	g_assert_no_error(error);
	g_assert_true(g_spawn_check_wait_status(status, &error));
	g_assert_no_error(error);
	g_strfreev(env);
}

void write_track_with_cover(Fixture *f, gchar **wav_out)
{
	static const gchar wav[] =
		"RIFF\xa4\x3e\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0"
		"\x40\x1f\0\0\x80\x3e\0\0\x02\0\x10\0data\x80\x3e\0\0";
	gchar *dir = g_build_filename(f->runtime_dir, "track", NULL);
	gchar *cover = g_build_filename(dir, "cover.png", NULL);
	GdkPixbuf *pix = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8,
					16, 16);
	GError *error = NULL;

	g_assert_cmpint(g_mkdir_with_parents(dir, 0700), ==, 0);
	g_assert_nonnull(pix);
	gdk_pixbuf_fill(pix, 0xff0000ffu);
	g_assert_true(gdk_pixbuf_save(pix, cover, "png", &error, NULL));
	g_assert_no_error(error);
	g_object_unref(pix);
	g_free(cover);
	*wav_out = g_build_filename(dir, "track.wav", NULL);
	{
		gboolean written = g_file_set_contents(*wav_out, wav,
						       sizeof (wav), &error);

		g_assert_no_error(error);
		g_assert_true(written);
	}
	g_free(dir);
}
