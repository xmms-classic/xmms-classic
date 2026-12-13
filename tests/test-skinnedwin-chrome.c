/*  XMMS - Cross-platform multimedia player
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

#include "../xmms/skinnedwin_chrome.h"

static void test_player_show_plan(void)
{
	SkinnedShowPlan plan =
		skinnedwin_chrome_show_plan(SKINNED_ROLE_PLAYER, FALSE);

	g_assert_true(plan.draw);
	g_assert_false(plan.resize);
	g_assert_true(plan.raise);
	g_assert_true(plan.shape);

	plan = skinnedwin_chrome_show_plan(SKINNED_ROLE_PLAYER, TRUE);
	g_assert_false(plan.draw);
	g_assert_false(plan.resize);
	g_assert_false(plan.raise);
	g_assert_true(plan.shape);
}

static void test_panel_show_plan(void)
{
	SkinnedRole roles[] = { SKINNED_ROLE_PLAYLIST, SKINNED_ROLE_EQUALIZER };
	guint i;

	for (i = 0; i < G_N_ELEMENTS(roles); i++)
	{
		SkinnedShowPlan plan =
			skinnedwin_chrome_show_plan(roles[i], FALSE);

		g_assert_true(plan.draw);
		g_assert_true(plan.resize);
		g_assert_false(plan.raise);
		g_assert_false(plan.shape);

		plan = skinnedwin_chrome_show_plan(roles[i], TRUE);
		g_assert_true(plan.draw);
		g_assert_true(plan.resize);
		g_assert_false(plan.raise);
		g_assert_false(plan.shape);
	}
}

static void test_shell_placement(void)
{
	g_assert_false(skinnedwin_chrome_transient(SKINNED_ROLE_PLAYER));
	g_assert_true(skinnedwin_chrome_transient(SKINNED_ROLE_PLAYLIST));
	g_assert_true(skinnedwin_chrome_transient(SKINNED_ROLE_EQUALIZER));
}

static void test_visibility_gates(void)
{
	g_assert_true(skinnedwin_chrome_draw_requires_visible
		      (SKINNED_ROLE_PLAYER));
	g_assert_true(skinnedwin_chrome_shape_requires_visible
		      (SKINNED_ROLE_PLAYER));
	g_assert_false(skinnedwin_chrome_raise_requires_visible
		       (SKINNED_ROLE_PLAYER));

	g_assert_false(skinnedwin_chrome_draw_requires_visible
		       (SKINNED_ROLE_PLAYLIST));
	g_assert_true(skinnedwin_chrome_raise_requires_visible
		      (SKINNED_ROLE_PLAYLIST));
	g_assert_false(skinnedwin_chrome_draw_requires_visible
		       (SKINNED_ROLE_EQUALIZER));
	g_assert_true(skinnedwin_chrome_raise_requires_visible
		      (SKINNED_ROLE_EQUALIZER));
}

static void test_none_role_is_neutral(void)
{
	SkinnedShowPlan plan =
		skinnedwin_chrome_show_plan(SKINNED_ROLE_NONE, TRUE);

	g_assert_false(skinnedwin_chrome_transient(SKINNED_ROLE_NONE));
	g_assert_false(skinnedwin_chrome_draw_requires_visible
		       (SKINNED_ROLE_NONE));
	g_assert_false(skinnedwin_chrome_shape_requires_visible
		       (SKINNED_ROLE_NONE));
	g_assert_false(skinnedwin_chrome_raise_requires_visible
		       (SKINNED_ROLE_NONE));
	g_assert_false(skinnedwin_chrome_present_on_raise
		       (SKINNED_ROLE_NONE));
	g_assert_true(plan.draw);
	g_assert_false(plan.shape);
}

static void test_shape_on_configure(void)
{
	g_assert_true(skinnedwin_chrome_shape_on_configure
		      (SKINNED_ROLE_PLAYER));
	g_assert_false(skinnedwin_chrome_shape_on_configure
		       (SKINNED_ROLE_PLAYLIST));
	g_assert_false(skinnedwin_chrome_shape_on_configure
		       (SKINNED_ROLE_EQUALIZER));
}

static void test_raise_style(void)
{
	g_assert_false(skinnedwin_chrome_present_on_raise(SKINNED_ROLE_PLAYER));
	g_assert_false(skinnedwin_chrome_present_on_raise
		       (SKINNED_ROLE_PLAYLIST));
	g_assert_true(skinnedwin_chrome_present_on_raise
		      (SKINNED_ROLE_EQUALIZER));
}

static void test_shade_and_recreate(void)
{
	g_assert_true(skinnedwin_chrome_draw_on_recreate(SKINNED_ROLE_PLAYER));
	g_assert_false(skinnedwin_chrome_draw_on_recreate
		       (SKINNED_ROLE_PLAYLIST));
	g_assert_false(skinnedwin_chrome_draw_on_recreate
		       (SKINNED_ROLE_EQUALIZER));

	g_assert_false(skinnedwin_chrome_resize_shell_on_shade
		       (SKINNED_ROLE_PLAYER));
	g_assert_true(skinnedwin_chrome_resize_shell_on_shade
		      (SKINNED_ROLE_PLAYLIST));
	g_assert_false(skinnedwin_chrome_resize_shell_on_shade
		       (SKINNED_ROLE_EQUALIZER));
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);

	g_test_add_func("/skinnedwin-chrome/player-show-plan",
			test_player_show_plan);
	g_test_add_func("/skinnedwin-chrome/panel-show-plan",
			test_panel_show_plan);
	g_test_add_func("/skinnedwin-chrome/shell-placement",
			test_shell_placement);
	g_test_add_func("/skinnedwin-chrome/visibility-gates",
			test_visibility_gates);
	g_test_add_func("/skinnedwin-chrome/shape-on-configure",
			test_shape_on_configure);
	g_test_add_func("/skinnedwin-chrome/none-role-is-neutral",
			test_none_role_is_neutral);
	g_test_add_func("/skinnedwin-chrome/raise-style", test_raise_style);
	g_test_add_func("/skinnedwin-chrome/shade-and-recreate",
			test_shade_and_recreate);

	return g_test_run();
}
