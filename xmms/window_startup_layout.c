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
#include "window_startup_layout.h"
#include <string.h>

#define WINDOW_SKIN_MAIN_W 275
#define WINDOW_SKIN_MAIN_H 116
#define WINDOW_SKIN_EQ_W 275
#define WINDOW_SKIN_EQ_H 116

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

		if (!present[i])
			continue;
		startup_role_size(c, scale, i, &w, &h);
		sized[i] = (WindowRect) { shown[i].x, shown[i].y, w, h };
		if (i == 0)
		{
			c->player_x = shown[0].x;
			c->player_y = shown[0].y;
			c->player_geometry_state = WINDOW_GEOMETRY_VALID;
		}
		else if (i == 1)
		{
			c->equalizer_x = shown[1].x;
			c->equalizer_y = shown[1].y;
			c->equalizer_geometry_state = WINDOW_GEOMETRY_VALID;
		}
		else if (i == 2)
		{
			c->playlist_x = shown[2].x;
			c->playlist_y = shown[2].y;
			c->playlist_geometry_state = WINDOW_GEOMETRY_VALID;
		}
		else
		{
			c->cover_x = shown[3].x;
			c->cover_y = shown[3].y;
			c->cover_geometry_state = WINDOW_GEOMETRY_VALID;
			c->cover_position_override = TRUE;
			c->cover_override_x = shown[3].x;
			c->cover_override_y = shown[3].y;
			c->cover_override_width = MAX(c->cover_width, 1);
			c->cover_override_height = MAX(c->cover_height, 1);
		}
	}
	window_layout_apply_sizes(scale, sized, present);
	return TRUE;
}
