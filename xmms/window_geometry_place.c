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

#include "window_geometry.h"

static gboolean rect_fits_workarea(const WindowRect *rect,
				   const WindowRect *workarea)
{
	return rect->x >= workarea->x && rect->y >= workarea->y &&
		rect->x + rect->width <= workarea->x + workarea->width &&
		rect->y + rect->height <=
		workarea->y + workarea->height;
}

static gboolean rect_overlaps_any(const WindowRect *rect,
				  const WindowRect *obstacles,
				  gint count)
{
	gint i;

	for (i = 0; i < count; i++)
	{
		const WindowRect *o = &obstacles[i];

		if (rect->x < o->x + o->width &&
		    o->x < rect->x + rect->width &&
		    rect->y < o->y + o->height &&
		    o->y < rect->y + rect->height)
			return TRUE;
	}
	return FALSE;
}

static void candidate_around(const WindowRect *o, gint width, gint height,
			     gint order[4], WindowRect out[4])
{
	WindowRect list[4] = {
		{ o->x, o->y - height, width, height },
		{ o->x - width, o->y, width, height },
		{ o->x + o->width, o->y, width, height },
		{ o->x, o->y + o->height, width, height },
	};
	gint i;

	for (i = 0; i < 4; i++)
		out[i] = list[order[i]];
}

static void clampi_rect(WindowRect *rect, const WindowRect *workarea)
{
	gint max_x = MAX(workarea->x, workarea->x + workarea->width -
			 rect->width);
	gint max_y = MAX(workarea->y, workarea->y + workarea->height -
			 rect->height);

	rect->x = CLAMP(rect->x, workarea->x, max_x);
	rect->y = CLAMP(rect->y, workarea->y, max_y);
}

WindowRect window_geometry_safe_placement(const WindowRect *obstacles,
					  gint obstacle_count,
					  gint width, gint height,
					  const WindowRect *workarea,
					  WindowPlacementRole role)
{
	WindowRect fallback = { 0, 0, MAX(width, 1), MAX(height, 1) };
	WindowRect wa = { 0, 0, 1280, 1024 };
	gint order[4] = { 0, 1, 2, 3 };
	gint i, pass;

	if (workarea && workarea->width > 0 && workarea->height > 0)
		wa = *workarea;
	if (width <= 0 || height <= 0)
		return fallback;
	if (role == WINDOW_ROLE_PLAYER)
	{
		order[0] = 0;
		order[1] = 1;
		order[2] = 2;
		order[3] = 3;
	}
	else if (role == WINDOW_ROLE_EQUALIZER)
	{
		order[0] = 3;
		order[1] = 2;
		order[2] = 1;
		order[3] = 0;
	}
	else
	{
		order[0] = 3;
		order[1] = 2;
		order[2] = 1;
		order[3] = 0;
	}
	for (pass = 0; pass < 2; pass++)
	{
		gint c;

		for (c = 0; c < 4; c++)
		{
			for (i = 0; i < obstacle_count; i++)
			{
				WindowRect cands[4];
				WindowRect cand;

				candidate_around(&obstacles[i], width,
						 height, order, cands);
				cand = cands[c];
				if (pass == 1)
					clampi_rect(&cand, &wa);
				if (!rect_fits_workarea(&cand, &wa))
					continue;
				if (rect_overlaps_any(&cand, obstacles,
						      obstacle_count))
					continue;
				return cand;
			}
		}
	}
	fallback.x = wa.x;
	fallback.y = wa.y;
	clampi_rect(&fallback, &wa);
	return fallback;
}
