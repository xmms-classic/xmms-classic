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
#include "skinnedwin_chrome.h"

typedef struct
{
	gboolean transient;
	gboolean draw_on_recreate;
	gboolean draw_requires_visible;
	gboolean shape_on_configure;
	gboolean shape_requires_visible;
	gboolean raise_requires_visible;
	gboolean present_on_raise;
	gboolean resize_shell_on_shade;
	gboolean draw_with_decorations;
	gboolean resize_on_show;
	gboolean raise_on_show;
	gboolean shape_on_show;
}
SkinnedWindowChrome;

static const SkinnedWindowChrome player_chrome = {
	.transient = FALSE,
	.draw_on_recreate = TRUE,
	.draw_requires_visible = TRUE,
	.shape_on_configure = TRUE,
	.shape_requires_visible = TRUE,
	.raise_requires_visible = FALSE,
	.present_on_raise = FALSE,
	.resize_shell_on_shade = FALSE,
	.draw_with_decorations = FALSE,
	.resize_on_show = FALSE,
	.raise_on_show = TRUE,
	.shape_on_show = TRUE
};

static const SkinnedWindowChrome playlist_chrome = {
	.transient = TRUE,
	.draw_on_recreate = FALSE,
	.draw_requires_visible = FALSE,
	.shape_on_configure = FALSE,
	.shape_requires_visible = FALSE,
	.raise_requires_visible = TRUE,
	.present_on_raise = FALSE,
	.resize_shell_on_shade = TRUE,
	.draw_with_decorations = TRUE,
	.resize_on_show = TRUE,
	.raise_on_show = FALSE,
	.shape_on_show = FALSE
};

static const SkinnedWindowChrome equalizer_chrome = {
	.transient = TRUE,
	.draw_on_recreate = FALSE,
	.draw_requires_visible = FALSE,
	.shape_on_configure = FALSE,
	.shape_requires_visible = FALSE,
	.raise_requires_visible = TRUE,
	.present_on_raise = TRUE,
	.resize_shell_on_shade = FALSE,
	.draw_with_decorations = TRUE,
	.resize_on_show = TRUE,
	.raise_on_show = FALSE,
	.shape_on_show = FALSE
};

static const SkinnedWindowChrome neutral_chrome = {
	.transient = FALSE,
	.draw_on_recreate = FALSE,
	.draw_requires_visible = FALSE,
	.shape_on_configure = FALSE,
	.shape_requires_visible = FALSE,
	.raise_requires_visible = FALSE,
	.present_on_raise = FALSE,
	.resize_shell_on_shade = FALSE,
	.draw_with_decorations = TRUE,
	.resize_on_show = FALSE,
	.raise_on_show = FALSE,
	.shape_on_show = FALSE
};

static const SkinnedWindowChrome *chrome_for_role(SkinnedRole role)
{
	switch (role)
	{
	case SKINNED_ROLE_PLAYER:
		return &player_chrome;
	case SKINNED_ROLE_PLAYLIST:
		return &playlist_chrome;
	case SKINNED_ROLE_EQUALIZER:
		return &equalizer_chrome;
	case SKINNED_ROLE_NONE:
		break;
	}
	return &neutral_chrome;
}

gboolean skinnedwin_chrome_transient(SkinnedRole role)
{
	return chrome_for_role(role)->transient;
}

gboolean skinnedwin_chrome_draw_on_recreate(SkinnedRole role)
{
	return chrome_for_role(role)->draw_on_recreate;
}

gboolean skinnedwin_chrome_draw_requires_visible(SkinnedRole role)
{
	return chrome_for_role(role)->draw_requires_visible;
}

gboolean skinnedwin_chrome_shape_on_configure(SkinnedRole role)
{
	return chrome_for_role(role)->shape_on_configure;
}

gboolean skinnedwin_chrome_shape_requires_visible(SkinnedRole role)
{
	return chrome_for_role(role)->shape_requires_visible;
}

gboolean skinnedwin_chrome_raise_requires_visible(SkinnedRole role)
{
	return chrome_for_role(role)->raise_requires_visible;
}

gboolean skinnedwin_chrome_present_on_raise(SkinnedRole role)
{
	return chrome_for_role(role)->present_on_raise;
}

gboolean skinnedwin_chrome_resize_shell_on_shade(SkinnedRole role)
{
	return chrome_for_role(role)->resize_shell_on_shade;
}

SkinnedShowPlan skinnedwin_chrome_show_plan(SkinnedRole role,
					    gboolean decorated)
{
	const SkinnedWindowChrome *chrome = chrome_for_role(role);
	SkinnedShowPlan plan;
	gboolean wm_presents = decorated && !chrome->draw_with_decorations;

	plan.draw = !wm_presents;
	plan.resize = !wm_presents && chrome->resize_on_show;
	plan.raise = !wm_presents && chrome->raise_on_show;
	plan.shape = chrome->shape_on_show;

	return plan;
}
