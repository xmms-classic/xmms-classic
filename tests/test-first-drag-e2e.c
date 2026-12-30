/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "test-placement-cancel-support.h"
#include "ui-case-set.h"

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
		"playlist_width=275\nplaylist_height=120\n"
		"enabled_gplugins=libcoverviewerxp.so\n"
		"[coverviewerxp]\n"
		"coverviewerxp_default_applied=TRUE\n"
		"window_x=900\nwindow_y=400\n"
		"window_width=250\nwindow_height=230\n",
		scale, scale);
}

static void assert_configured_start(gint index, gint scale, const Box *box)
{
	Box want = { 0 };

	if (index == PL_IDX)
		want = (Box) { 20, 400, 275 * scale, 120 * scale };
	else if (index == CVR_IDX)
		want = (Box) { 900, 400, 250 * scale, 230 * scale };
	else
		return;
	g_assert_true(same_box(box, &want));
}

static GPid spawn_traced_player(const gchar *root, const gchar *dir,
				gchar **trace_out)
{
	gchar *trace = g_build_filename(root, "trace.jsonl", NULL);
	GPid child;

	g_setenv("XMMS_TRACE", "1", TRUE);
	g_setenv("XMMS_TRACE_FILE", trace, TRUE);
	g_setenv("XMMS_TRACE_CORRELATION", "first-drag", TRUE);
	child = spawn_player(root, dir);
	g_unsetenv("XMMS_TRACE");
	g_unsetenv("XMMS_TRACE_FILE");
	g_unsetenv("XMMS_TRACE_CORRELATION");
	*trace_out = trace;
	return child;
}

static void wait_paint(const gchar *trace_path, gint index)
{
	static const gchar *const details[] = {
		"XMMS_Player", "XMMS_Equalizer", "cover", "XMMS_Playlist"
	};
	gchar *needle = g_strdup_printf(
		"\"stage\":\"input.paint\",\"detail\":\"%s\"",
		details[index]);
	guint attempt;

	for (attempt = 0; attempt < 1000; attempt++)
	{
		gchar *text = NULL;
		gboolean seen;

		seen = g_file_get_contents(trace_path, &text, NULL, NULL) &&
			strstr(text, needle) != NULL;
		g_free(text);
		if (seen)
		{
			g_free(needle);
			return;
		}
		g_usleep(5000);
	}
	g_test_message("missing %s", needle);
	g_free(needle);
	g_assert_not_reached();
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
	static const gint targets[] = {
		MAIN_IDX, EQ_IDX, PL_IDX, CVR_IDX
	};
	gint scale;

	for (scale = 1; scale <= ui_case_scale_limit(); scale++)
	{
		guint target;

		for (target = 0; target < G_N_ELEMENTS(targets); target++)
		{
			const gint index = targets[target];
			gchar *root = g_dir_make_tmp(
				"xmms-first-drag-XXXXXX", NULL);
			gchar *dir = g_build_filename(root, "profile", NULL);
			gchar *cfg_text = first_drag_config(scale);
			Display *d = open_display();
			Window wins[4];
			Box start, settled;
			GPid child;
			gchar *trace;

			write_user_config(dir, cfg_text);
			g_free(cfg_text);
			child = spawn_traced_player(root, dir, &trace);
			find_windows(d, wins);
			wait_paint(trace, index);
			wait_stable(d, wins[index], &start);
			assert_configured_start(index, scale, &start);
			immediate_first_drag(d, wins[index], &start,
					     40, 30, &settled);
			quit_cleanly(child);
			XCloseDisplay(d);
			test_remove_tree(root);
			g_free(trace);
			g_free(root);
			g_free(dir);
		}
	}
}

static void test_stationary_press_does_not_move(void)
{
	static const gint targets[] = { PL_IDX, CVR_IDX };
	gint scale;

	for (scale = 1; scale <= ui_case_scale_limit(); scale++)
	{
		guint target;

		for (target = 0; target < G_N_ELEMENTS(targets); target++)
		{
			const gint index = targets[target];
			gchar *root = g_dir_make_tmp(
				"xmms-first-press-XXXXXX", NULL);
			gchar *dir = g_build_filename(root, "profile", NULL);
			gchar *cfg_text = first_drag_config(scale);
			Display *d = open_display();
			Window wins[4];
			Box start, held, released;
			GPid child;
			gchar *trace;

			write_user_config(dir, cfg_text);
			g_free(cfg_text);
			child = spawn_traced_player(root, dir, &trace);
			find_windows(d, wins);
			wait_paint(trace, index);
			wait_stable(d, wins[index], &start);
			assert_configured_start(index, scale, &start);
			motion(d, start.x + 60, start.y + 6);
			button(d, TRUE);
			g_usleep(300000);
			wait_stable(d, wins[index], &held);
			g_assert_true(same_box(&held, &start));
			button(d, FALSE);
			wait_stable(d, wins[index], &released);
			g_assert_true(same_box(&released, &start));
			quit_cleanly(child);
			XCloseDisplay(d);
			test_remove_tree(root);
			g_free(trace);
			g_free(root);
			g_free(dir);
		}
	}
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_message("ui-case-set=%s scale-limit=%d", ui_case_set_name(),
		       ui_case_scale_limit());
	g_test_add_func("/first-drag/after-startup-scales",
			test_immediate_first_drag_scales);
	g_test_add_func("/first-drag/stationary-press-scales",
			test_stationary_press_does_not_move);
	return g_test_run();
}
