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

#include "window_layout.h"
#include <glib.h>

void window_layout_scale_device(WindowRect *rects, const WindowLayoutSize *sizes,
				gint pixel_step, const gboolean *present,
				gdouble ratio)
{
	gint w[WINDOW_LAYOUT_ROLE_COUNT], h[WINDOW_LAYOUT_ROLE_COUNT];

	g_return_if_fail(pixel_step > 0);
	/* Match GTK's whole logical pixels before testing and restoring contacts. */
	for (gint i = 0; i < WINDOW_LAYOUT_ROLE_COUNT; i++) {
		if (!present[i])
			continue;
		rects[i].width -= rects[i].width % pixel_step;
		rects[i].height -= rects[i].height % pixel_step;
		w[i] = sizes[i].width - sizes[i].width % pixel_step;
		h[i] = sizes[i].height - sizes[i].height % pixel_step;
	}
	window_geometry_scale_layout(rects, w, h, present,
				     WINDOW_LAYOUT_ROLE_COUNT, ratio);
}

static gint axis_shift(gint start, gint extent, gint wa_start, gint wa_extent)
{
	gint wa_end = wa_start + wa_extent;

	if (wa_extent <= 0 || extent <= 0)
		return 0;
	if (extent <= wa_extent)
	{
		if (start < wa_start)
			return wa_start - start;
		if (start + extent > wa_end)
			return wa_end - (start + extent);
		return 0;
	}
	if (start < wa_start)
		return wa_start - start;
	if (start >= wa_end)
		return (wa_end - 1) - start;
	return 0;
}

static void fit_with_areas(WindowRect *rects, const gboolean *present,
			   gint count, const WindowRect *group_rects,
			   const WindowRect *workareas)
{
	gint parent[8];
	gint i, j;

	if (!workareas)
		return;
	if (!group_rects)
		group_rects = rects;
	for (i = 0; i < count; i++)
		parent[i] = i;
	for (i = 0; i < count; i++)
	{
		if (!present[i])
			continue;
		for (j = i + 1; j < count; j++)
		{
			gint k;

			if (!present[j] ||
			    !window_rects_touch(&group_rects[i],
						&group_rects[j]))
				continue;
			{
				gint root = parent[i];

				parent[j] = root;
				for (k = j + 1; k < count; k++)
					if (parent[k] == j)
						parent[k] = root;
			}
		}
	}
	for (i = 0; i < count; i++)
	{
		gint min_x = G_MAXINT, min_y = G_MAXINT;
		gint max_x = G_MININT, max_y = G_MININT;
		gint dx, dy, root;

		if (!present[i])
			continue;
		root = parent[i];
		for (j = 0; j < count; j++)
		{
			if (!present[j] || parent[j] != root)
				continue;
			min_x = MIN(min_x, rects[j].x);
			min_y = MIN(min_y, rects[j].y);
			max_x = MAX(max_x, rects[j].x + rects[j].width);
			max_y = MAX(max_y, rects[j].y + rects[j].height);
		}
		if (min_x > max_x || workareas[root].width <= 0 ||
		    workareas[root].height <= 0)
			continue;
		dx = axis_shift(min_x, max_x - min_x, workareas[root].x,
				workareas[root].width);
		dy = axis_shift(min_y, max_y - min_y, workareas[root].y,
				workareas[root].height);
		if (dx == 0 && dy == 0)
			continue;
		for (j = 0; j < count; j++)
		{
			if (!present[j] || parent[j] != root)
				continue;
			rects[j].x += dx;
			rects[j].y += dy;
		}
	}
}

void window_layout_fit_workarea(WindowRect *rects, const gboolean *present,
				gint count, const WindowRect *group_rects,
				const WindowRect *workarea)
{
	WindowRect areas[8];
	gint i;

	g_return_if_fail(rects != NULL && present != NULL);
	g_return_if_fail(count > 0 && count <= 8);
	if (!workarea || workarea->width <= 0 || workarea->height <= 0)
		return;
	for (i = 0; i < count; i++)
		areas[i] = *workarea;
	fit_with_areas(rects, present, count, group_rects, areas);
}

void window_layout_fit_workareas(WindowRect *rects, const gboolean *present,
				 gint count, const WindowRect *group_rects,
				 const WindowRect *workareas)
{
	g_return_if_fail(rects != NULL && present != NULL);
	g_return_if_fail(count > 0 && count <= 8);
	if (!workareas)
		return;
	fit_with_areas(rects, present, count, group_rects, workareas);
}
