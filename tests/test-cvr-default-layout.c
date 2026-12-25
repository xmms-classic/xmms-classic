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

#include <glib.h>
#include <gdk/gdk.h>

#include "xmms/cvr_default.h"

static void assert_rect(const GdkRectangle *rect, gint x, gint y, gint w,
			gint h)
{
	g_assert_cmpint(rect->x, ==, x);
	g_assert_cmpint(rect->y, ==, y);
	g_assert_cmpint(rect->width, ==, w);
	g_assert_cmpint(rect->height, ==, h);
}

static void assert_fresh_nominal(gint scale)
{
	GdkRectangle wa = { 0, 0, 3000, 2000 };
	CvrDefaultLayout layout;
	gint block_w = 550 * scale;
	gint block_h = 464 * scale;
	gint x = (3000 - block_w) / 2;
	gint y = (2000 - block_h) / 2;

	cvr_default_fresh_layout(scale, 232, &wa, &layout);
	assert_rect(&layout.main_rect, x, y, 275 * scale, 116 * scale);
	assert_rect(&layout.equalizer_rect, x, y + 116 * scale, 275 * scale,
		    116 * scale);
	assert_rect(&layout.cvr_rect, x + 275 * scale, y, 275 * scale,
		    232 * scale);
	assert_rect(&layout.playlist_rect, x, y + 232 * scale, 550 * scale,
		    232 * scale);
}

static void test_fresh_scale_1(void)
{
	assert_fresh_nominal(1);
}

static void test_fresh_scale_2(void)
{
	assert_fresh_nominal(2);
}

static void test_fresh_scale_3(void)
{
	assert_fresh_nominal(3);
}

static void test_workarea_offset_centering(void)
{
	GdkRectangle wa = { 40, 70, 2000, 1100 };
	CvrDefaultLayout layout;

	cvr_default_fresh_layout(2, 232, &wa, &layout);
	assert_rect(&layout.main_rect, 490, 156, 550, 232);
	assert_rect(&layout.playlist_rect, 490, 620, 1100, 464);
	assert_rect(&layout.cvr_rect, 1040, 156, 550, 464);
}

static void test_small_workarea_clamping(void)
{
	GdkRectangle narrow = { 0, 0, 900, 600 };
	GdkRectangle offset = { 30, 50, 600, 400 };
	GdkRectangle tiny = { 50, 40, 300, 200 };
	CvrDefaultLayout layout;

	cvr_default_fresh_layout(1, 232, &narrow, &layout);
	assert_rect(&layout.main_rect, 175, 68, 275, 116);
	assert_rect(&layout.equalizer_rect, 175, 184, 275, 116);
	assert_rect(&layout.cvr_rect, 450, 68, 275, 232);
	assert_rect(&layout.playlist_rect, 175, 300, 550, 232);

	cvr_default_fresh_layout(1, 232, &offset, &layout);
	assert_rect(&layout.main_rect, 55, 50, 275, 116);
	assert_rect(&layout.equalizer_rect, 55, 166, 275, 116);
	assert_rect(&layout.cvr_rect, 330, 50, 275, 232);
	assert_rect(&layout.playlist_rect, 55, 282, 550, 232);

	cvr_default_fresh_layout(3, 232, &tiny, &layout);
	g_assert_cmpint(layout.main_rect.x, ==, 50);
	g_assert_cmpint(layout.main_rect.y, ==, 40);
	g_assert_cmpint(layout.equalizer_rect.x, ==, 50);
	g_assert_cmpint(layout.equalizer_rect.y, ==, layout.main_rect.y +
			layout.main_rect.height);
	g_assert_cmpint(layout.playlist_rect.x, ==, 50);
	g_assert_cmpint(layout.playlist_rect.y, ==, layout.equalizer_rect.y +
			layout.equalizer_rect.height);
	g_assert_cmpint(layout.cvr_rect.x, ==, layout.main_rect.x +
			layout.main_rect.width);
	g_assert_cmpint(layout.cvr_rect.y, ==, layout.main_rect.y);
}

static void assert_measured_case(const GdkRectangle *main_r,
				 const GdkRectangle *eq_r,
				 const GdkRectangle *pl_r, gint scale,
				 const GdkRectangle *want_eq,
				 const GdkRectangle *want_pl,
				 const GdkRectangle *want_cvr)
{
	CvrDefaultSeams seams;

	cvr_default_align_measured(main_r, eq_r, pl_r, scale, &seams);
	g_assert_true(gdk_rectangle_equal(&seams.equalizer_rect, want_eq));
	g_assert_true(gdk_rectangle_equal(&seams.playlist_rect, want_pl));
	g_assert_true(gdk_rectangle_equal(&seams.cvr_pixel_rect, want_cvr));
	g_assert_cmpint(seams.cvr_skin_width, ==, 275);
	g_assert_cmpint(seams.cvr_skin_height, ==, 232);

	g_assert_cmpint(seams.equalizer_rect.y, ==, main_r->y + main_r->height);
	g_assert_cmpint(seams.equalizer_rect.x, ==, main_r->x);
	g_assert_cmpint(seams.playlist_rect.y, ==, seams.equalizer_rect.y +
			seams.equalizer_rect.height);
	g_assert_cmpint(seams.playlist_rect.x, ==, main_r->x);
	g_assert_cmpint(seams.cvr_pixel_rect.x, ==, main_r->x + main_r->width);
	g_assert_cmpint(seams.cvr_pixel_rect.y, ==, main_r->y);
	g_assert_cmpint(seams.cvr_pixel_rect.y + seams.cvr_pixel_rect.height, ==,
			seams.playlist_rect.y);
	g_assert_cmpint(seams.cvr_pixel_rect.x + seams.cvr_pixel_rect.width, ==,
			seams.playlist_rect.x + seams.playlist_rect.width);
}

static void test_measured_seam_nominal_scales(void)
{
	GdkRectangle m1 = { 10, 20, 275, 116 };
	GdkRectangle e1 = { 40, 140, 275, 116 };
	GdkRectangle p1 = { 5, 250, 550, 232 };
	GdkRectangle we1 = { 10, 136, 275, 116 };
	GdkRectangle wp1 = { 10, 252, 550, 232 };
	GdkRectangle wc1 = { 285, 20, 275, 232 };
	GdkRectangle m2 = { 90, 48, 550, 232 };
	GdkRectangle e2 = { 95, 300, 550, 232 };
	GdkRectangle p2 = { 80, 520, 1100, 464 };
	GdkRectangle we2 = { 90, 280, 550, 232 };
	GdkRectangle wp2 = { 90, 512, 1100, 464 };
	GdkRectangle wc2 = { 640, 48, 550, 464 };
	GdkRectangle m3 = { 455, 24, 825, 348 };
	GdkRectangle e3 = { 455, 400, 825, 348 };
	GdkRectangle p3 = { 450, 730, 1650, 696 };
	GdkRectangle we3 = { 455, 372, 825, 348 };
	GdkRectangle wp3 = { 455, 720, 1650, 696 };
	GdkRectangle wc3 = { 1280, 24, 825, 696 };

	assert_measured_case(&m1, &e1, &p1, 1, &we1, &wp1, &wc1);
	assert_measured_case(&m2, &e2, &p2, 2, &we2, &wp2, &wc2);
	assert_measured_case(&m3, &e3, &p3, 3, &we3, &wp3, &wc3);
}

static void test_measured_seam_scale_1_measured_offsets(void)
{
	GdkRectangle m = { 100, 50, 275, 116 };
	GdkRectangle e = { 120, 170, 275, 116 };
	GdkRectangle p = { 98, 300, 550, 232 };
	GdkRectangle we = { 100, 166, 275, 116 };
	GdkRectangle wp = { 100, 282, 550, 232 };
	GdkRectangle wc = { 375, 50, 275, 232 };

	assert_measured_case(&m, &e, &p, 1, &we, &wp, &wc);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/cvr-default-layout/fresh-scale-1", test_fresh_scale_1);
	g_test_add_func("/cvr-default-layout/fresh-scale-2", test_fresh_scale_2);
	g_test_add_func("/cvr-default-layout/fresh-scale-3", test_fresh_scale_3);
	g_test_add_func("/cvr-default-layout/workarea-offset-centering",
			test_workarea_offset_centering);
	g_test_add_func("/cvr-default-layout/small-workarea-clamping",
			test_small_workarea_clamping);
	g_test_add_func("/cvr-default-layout/measured-seam-nominal-scales",
			test_measured_seam_nominal_scales);
	g_test_add_func("/cvr-default-layout/measured-seam-scale-1-offsets",
			test_measured_seam_scale_1_measured_offsets);
	return g_test_run();
}
