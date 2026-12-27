/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "test-placement-cancel-support.h"

static gchar *first_drag_config(gint scale)
{
	return g_strdup_printf(
		"[xmms]\n"
		"save_window_positions=TRUE\n"
		"window_scale=%d\n"
		"skin_autoscale=FALSE\n"
		"skin_enlarge=FALSE\n"
		"skin_scale=%d.0\n"
		"snap_windows=FALSE\n"
		"player_visible=TRUE\n"
		"player_x=20\nplayer_y=20\n"
		"equalizer_visible=TRUE\n"
		"equalizer_x=900\nequalizer_y=20\n"
		"playlist_visible=TRUE\n"
		"playlist_x=20\nplaylist_y=400\n"
		"playlist_width=250\nplaylist_height=120\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n"
		"window_x=900\nwindow_y=400\n"
		"window_width=250\nwindow_height=200\n",
		scale, scale);
}

static void wait_box_equal(Display *d, Window w, const Box *want)
{
	Box got = { 0 };
	guint attempt;

	for (attempt = 0; attempt < 400; attempt++)
	{
		if (measure(d, w, &got) && same_box(&got, want))
			return;
		g_usleep(5000);
	}
	g_test_message("got %d,%d %dx%d want %d,%d %dx%d",
		       got.x, got.y, got.w, got.h,
		       want->x, want->y, want->w, want->h);
	g_assert_true(same_box(&got, want));
}

static void immediate_first_drag(Display *d, Window w, const Box *start,
				 gint dx, gint dy, Box *settled)
{
	Box want = *start;
	Box after;

	want.x += dx;
	want.y += dy;
	motion(d, start->x + 60, start->y + 6);
	button(d, TRUE);
	XTestFakeMotionEvent(d, -1, start->x + 60 + dx,
			     start->y + 6 + dy, CurrentTime);
	XSync(d, False);
	wait_box_equal(d, w, &want);
	button(d, FALSE);
	wait_stable(d, w, settled);
	g_assert_true(same_box(settled, &want));
	g_usleep(300000);
	wait_stable(d, w, &after);
	g_assert_true(same_box(&after, &want));
}

static void test_immediate_first_drag_scales(void)
{
	gint scale;

	for (scale = 1; scale <= 3; scale++)
	{
		gint target;

		for (target = 0; target < 2; target++)
		{
			const gint index = target == 0 ? PL_IDX : CVR_IDX;
			gchar *root = g_dir_make_tmp(
				"xmms-first-drag-XXXXXX", NULL);
			gchar *dir = g_build_filename(root, "profile", NULL);
			gchar *cfg_text = first_drag_config(scale);
			Display *d = open_display();
			Window wins[4];
			Box start, settled;
			GPid child;

			write_user_config(dir, cfg_text);
			g_free(cfg_text);
			child = spawn_player(root, dir);
			find_windows(d, wins);
			wait_stable(d, wins[index], &start);
			immediate_first_drag(d, wins[index], &start,
					     40, 30, &settled);
			quit_cleanly(child);
			XCloseDisplay(d);
			test_remove_tree(root);
			g_free(root);
			g_free(dir);
		}
	}
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/first-drag/after-startup-scales",
			test_immediate_first_drag_scales);
	return g_test_run();
}
