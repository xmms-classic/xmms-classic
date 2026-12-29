/* SPDX-License-Identifier: GPL-2.0-or-later */
#include <glib.h>
#include <string.h>

#include "test-scale-seams-support.h"
#include "test-spawn-common.h"

static void drag_grip(Fixture *f, const Box *cover, gint scale)
{
	gint gx = cover->x + cover->width - 7 * scale;
	gint gy = cover->y + cover->height - 7 * scale;

	test_fake_pointer(f->display, gx, gy);
	test_fake_button(f->display, 1, TRUE);
	g_usleep(80000);
	test_fake_pointer(f->display, gx, gy + 2 * scale);
	g_usleep(150000);
	test_fake_button(f->display, 1, FALSE);
}

static void run_combo(gboolean main_top, gboolean cover_right)
{
	gint scale;

	for (scale = 1; scale <= 2; scale++)
	{
		gint target = scale + 1;
		Layout l = {
			scale, 80, 20, main_top, cover_right,
			TRUE, TRUE, TRUE, FALSE, FALSE,
			275, 230, 0, 550
		};
		Layout matched = l;
		Fixture f;
		Box before[4], matched_boxes[4], target_boxes[4];

		matched.cover_h = 232;
		expected_layout(&l, scale, before);
		expected_layout(&matched, scale, matched_boxes);
		expected_enlarged_default(target, TRUE, FALSE, target_boxes);
		start_fixture(&f, layout_config(&l), TRUE);
		wait_boxes(&f, before);
		drag_grip(&f, &before[CVR_BOX], scale);
		wait_boxes(&f, matched_boxes);
		toggle_scale(&f, target_boxes);
		toggle_scale(&f, matched_boxes);
		g_assert_cmpint(test_unexpected_x_error, ==, 0);
		stop_fixture(&f);
	}
}

static void test_main_top_cover_left(void)
{
	run_combo(TRUE, FALSE);
}

static void test_main_top_cover_right(void)
{
	run_combo(TRUE, TRUE);
}

static void test_eq_top_cover_left(void)
{
	run_combo(FALSE, FALSE);
}

static void test_eq_top_cover_right(void)
{
	run_combo(FALSE, TRUE);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_unsetenv("XMMS_SOCKET_ABSTRACT");
	g_unsetenv("WAYLAND_DISPLAY");
	g_unsetenv("XMMS_USER_DIR");
	g_test_add_func("/scale-manual-match/main-top-cover-left",
			test_main_top_cover_left);
	g_test_add_func("/scale-manual-match/main-top-cover-right",
			test_main_top_cover_right);
	g_test_add_func("/scale-manual-match/eq-top-cover-left",
			test_eq_top_cover_left);
	g_test_add_func("/scale-manual-match/eq-top-cover-right",
			test_eq_top_cover_right);
	return g_test_run();
}
