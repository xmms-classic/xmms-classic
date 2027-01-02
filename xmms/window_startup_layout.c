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

#include "main.h"
#include "window_geometry.h"
#include "window_layout.h"
#include "cvr_default.h"
#include "util_scale.h"
#include "window_startup.h"
#include "window_startup_layout.h"
#include <string.h>

#define WINDOW_SKIN_MAIN_W 275
#define WINDOW_SKIN_MAIN_H 116
#define WINDOW_SKIN_EQ_W 275
#define WINDOW_SKIN_EQ_H 116
#define WINDOW_DEFAULT_PLAYLIST_W 550
#define WINDOW_DEFAULT_PLAYLIST_H 232
#define WINDOW_DEFAULT_COVER_W 275
#define WINDOW_DEFAULT_COVER_H 232

static void startup_role_size(const Config *c, gint scale, gint role,
			      gint *width, gint *height)
{
	gint eq_scale = c->eq_doublesize_linked ? scale : 1;

	if (role == 0)
	{
		*width = WINDOW_SKIN_MAIN_W * scale;
		*height = (c->player_shaded ? 14 : WINDOW_SKIN_MAIN_H) * scale;
	}
	else if (role == 1)
	{
		*width = WINDOW_SKIN_EQ_W * eq_scale;
		*height = (c->equalizer_shaded ? 14 : WINDOW_SKIN_EQ_H) * eq_scale;
	}
	else if (role == 2)
	{
		*width = c->playlist_width * scale;
		*height = (c->playlist_shaded ? 14 : c->playlist_height) * scale;
	}
	else
	{
		*width = MAX(c->cover_width, 1) * scale;
		*height = MAX(c->cover_height, 1) * scale;
	}
}

static gboolean overlaps(WindowRect a, WindowRect b)
{
	return a.x < b.x + b.width && b.x < a.x + a.width &&
	       a.y < b.y + b.height && b.y < a.y + a.height;
}

void window_startup_repair_stack(Config *c, gint scale)
{
	WindowRect player = {.x = c->player_x, .y = c->player_y};
	WindowRect eq = {.x = c->equalizer_x, .y = c->equalizer_y};
	WindowRect pl = {.x = c->playlist_x, .y = c->playlist_y};
	WindowRect cover = {.x = c->cover_x, .y = c->cover_y};
	WindowRect slots[4], wa;
	gboolean present[4] = {TRUE, TRUE, TRUE, FALSE};
	gint step = util_device_scale();

	if (c->window_scale <= 0 || !c->player_visible || !c->equalizer_visible ||
	    !c->playlist_visible || player.x != eq.x)
		return;
	startup_role_size(c, scale, WINDOW_LAYOUT_ROLE_PLAYER, &player.width, &player.height);
	startup_role_size(c, scale, WINDOW_LAYOUT_ROLE_EQUALIZER, &eq.width, &eq.height);
	startup_role_size(c, scale, WINDOW_LAYOUT_ROLE_PLAYLIST, &pl.width, &pl.height);
	player.width -= player.width % step;
	if (eq.y != player.y + player.height ||
	    !overlaps(pl, player) || !overlaps(pl, eq))
		return;

	/* A playlist straddling the docked seam obscures both control panels. */
	slots[0] = player;
	slots[1] = eq;
	slots[2] = (WindowRect){player.x, eq.y + eq.height, pl.width, pl.height};
	if (c->cover_geometry_state == WINDOW_GEOMETRY_VALID &&
	    cvr_default_plugin_listed(c->enabled_gplugins)) {
		startup_role_size(c, scale, WINDOW_LAYOUT_ROLE_COVER,
				  &cover.width, &cover.height);
		if (overlaps(cover, pl) || overlaps(cover, slots[2])) {
			present[3] = TRUE;
			cover.x = player.x + player.width;
			cover.y = player.y;
			slots[3] = cover;
			slots[2].y = MAX(slots[2].y, cover.y + cover.height);
		}
	}
	wa = window_startup_workarea(&player);
	window_layout_fit_workarea(slots, present, 4, NULL, &wa);
	c->player_x = slots[0].x;
	c->player_y = slots[0].y;
	c->equalizer_x = slots[1].x;
	c->equalizer_y = slots[1].y;
	c->playlist_x = slots[2].x;
	c->playlist_y = slots[2].y;
	if (present[3]) {
		c->cover_x = c->cover_override_x = slots[3].x;
		c->cover_y = c->cover_override_y = slots[3].y;
	}
}

gboolean window_startup_apply_saved_layout(Config *c, gint scale)
{
	WindowRect shown[4], sized[4];
	gboolean present[4];
	gint i;

	if (!c->save_window_position ||
	    !window_layout_load_shown(scale, shown, present))
		return FALSE;
	memset(sized, 0, sizeof (sized));
	for (i = 0; i < 4; i++)
	{
		gint w, h;
		gboolean recovered;

		if (!present[i])
			continue;
		startup_role_size(c, scale, i, &w, &h);
		recovered = c->position_meta[i].recovery_present;
		sized[i] = (WindowRect) { shown[i].x, shown[i].y, w, h };
		if (i == 0)
		{
			if (!recovered)
			{
				c->player_x = shown[0].x;
				c->player_y = shown[0].y;
			}
			else
			{
				c->player_display_x =
					c->position_meta[i].recovery_x;
				c->player_display_y =
					c->position_meta[i].recovery_y;
			}
			c->player_geometry_state = WINDOW_GEOMETRY_VALID;
		}
		else if (i == 1)
		{
			if (!recovered)
			{
				c->equalizer_x = shown[1].x;
				c->equalizer_y = shown[1].y;
			}
			else
			{
				c->equalizer_display_x =
					c->position_meta[i].recovery_x;
				c->equalizer_display_y =
					c->position_meta[i].recovery_y;
			}
			c->equalizer_geometry_state = WINDOW_GEOMETRY_VALID;
		}
		else if (i == 2)
		{
			if (!recovered)
			{
				c->playlist_x = shown[2].x;
				c->playlist_y = shown[2].y;
			}
			else
			{
				c->playlist_display_x =
					c->position_meta[i].recovery_x;
				c->playlist_display_y =
					c->position_meta[i].recovery_y;
			}
			c->playlist_geometry_state = WINDOW_GEOMETRY_VALID;
		}
		else
		{
			if (!recovered)
			{
				c->cover_x = shown[3].x;
				c->cover_y = shown[3].y;
				c->cover_position_override = TRUE;
				c->cover_override_x = shown[3].x;
				c->cover_override_y = shown[3].y;
				c->cover_override_width = MAX(c->cover_width, 1);
				c->cover_override_height = MAX(c->cover_height, 1);
			}
			else
			{
				c->cover_display_x =
					c->position_meta[i].recovery_x;
				c->cover_display_y =
					c->position_meta[i].recovery_y;
				c->cover_display_valid = TRUE;
			}
			c->cover_geometry_state = WINDOW_GEOMETRY_VALID;
		}
	}
	window_layout_apply_sizes(scale, sized, present);
	return TRUE;
}

void window_startup_apply_default_layout(Config *c, gint scale, const WindowRect *wa,
				 gboolean cover_layout)
{
	GdkRectangle area = { wa->x, wa->y, wa->width, wa->height };
	CvrDefaultLayout layout;

	cvr_default_fresh_layout(scale, cover_layout ?
				 WINDOW_DEFAULT_PLAYLIST_H : c->playlist_height,
				 &area, &layout);
	c->player_x = layout.main_rect.x;
	c->player_y = layout.main_rect.y;
	c->equalizer_x = layout.equalizer_rect.x;
	c->equalizer_y = layout.equalizer_rect.y;
	c->playlist_x = layout.playlist_rect.x;
	c->playlist_y = layout.playlist_rect.y;
	c->player_display_x = c->player_x;
	c->player_display_y = c->player_y;
	c->equalizer_display_x = c->equalizer_x;
	c->equalizer_display_y = c->equalizer_y;
	c->playlist_display_x = c->playlist_x;
	c->playlist_display_y = c->playlist_y;
	if (cover_layout)
	{
		c->playlist_width = WINDOW_DEFAULT_PLAYLIST_W;
		c->playlist_height = WINDOW_DEFAULT_PLAYLIST_H;
		c->layout_playlist_width = WINDOW_DEFAULT_PLAYLIST_W;
		c->layout_playlist_height = WINDOW_DEFAULT_PLAYLIST_H;
		c->cover_position_override = TRUE;
		c->cover_size_override = TRUE;
		c->cover_override_x = layout.cvr_rect.x;
		c->cover_override_y = layout.cvr_rect.y;
		c->cover_override_width = WINDOW_DEFAULT_COVER_W;
		c->cover_override_height = WINDOW_DEFAULT_COVER_H;
	}
}

void window_startup_cover_rect(Config *c, gint scale, WindowRect *rect,
			       WindowRect *drag)
{
	gint ix = c->cover_position_override ? c->cover_override_x : c->cover_x;
	gint iy = c->cover_position_override ? c->cover_override_y : c->cover_y;
	gint iw = c->cover_position_override ? c->cover_override_width :
		c->cover_width;
	gint ih = c->cover_position_override ? c->cover_override_height :
		c->cover_height;

	*rect = (WindowRect) { ix, iy, iw * scale, ih * scale };
	*drag = (WindowRect) {
		ix, iy, MAX(0, rect->width - 39 * scale), 40 * scale
	};
	c->cover_display_x = ix;
	c->cover_display_y = iy;
	c->cover_display_valid = TRUE;
}
