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

#include "window_recovery_internal.h"

gboolean window_recovery_window_accessible(const WindowRecoveryWindow *window,
					   const WindowRect *workareas,
					   gint workarea_count)
{
	return window_recovery_accessible_at(window, 0, 0, workareas,
					     workarea_count);
}

void window_recovery_plan(const WindowRecoveryInput *input,
			  WindowRecoveryResult *results)
{
	gint *parent, *members, *priority, *order;
	WindowRect *obstacles;
	gint n, i, j, group_count;

	g_return_if_fail(input != NULL && results != NULL);
	n = input->count;
	for (i = 0; i < n; i++)
	{
		results[i].rect = input->windows[i].rect;
		results[i].intended = input->windows[i].rect;
		results[i].accessible_before =
			input->windows[i].present &&
			window_recovery_accessible_at(
				&input->windows[i], 0, 0, input->workareas,
				input->workarea_count);
		results[i].moved = FALSE;
		results[i].has_recovery = FALSE;
		results[i].recovery = results[i].rect;
	}
	if (n <= 0 || !input->workareas || input->workarea_count <= 0)
		return;
	parent = g_new(gint, n);
	members = g_new(gint, n);
	priority = g_new(gint, n);
	order = g_new(gint, n);
	obstacles = g_new(WindowRect, n);
	for (i = 0; i < n; i++)
		parent[i] = i;
	for (i = 0; i < n; i++)
	{
		if (!input->windows[i].present)
			continue;
		for (j = i + 1; j < n; j++)
		{
			gint ri = i, rj = j;

			if (!input->windows[j].present ||
			    !window_rects_touch(
				    &input->windows[i].rect,
				    &input->windows[j].rect))
				continue;
			while (parent[ri] != ri)
				ri = parent[ri];
			while (parent[rj] != rj)
				rj = parent[rj];
			if (ri != rj)
				parent[rj] = ri;
		}
	}
	for (i = 0; i < n; i++)
	{
		gint root = i;

		if (!input->windows[i].present)
			continue;
		while (parent[root] != root)
			root = parent[root];
		parent[i] = root;
	}
	group_count = 0;
	for (i = 0; i < n; i++)
	{
		if (!input->windows[i].present || parent[i] != i)
			continue;
		priority[group_count] = input->windows[i].role;
		for (j = 0; j < n; j++)
			if (input->windows[j].present && parent[j] == i)
				priority[group_count] = MIN(
					priority[group_count],
					(gint) input->windows[j].role);
		order[group_count++] = i;
	}
	for (i = 0; i < group_count; i++)
	{
		for (j = i + 1; j < group_count; j++)
		{
			if (priority[j] < priority[i])
			{
				gint t = priority[i];
				gint r = order[i];

				priority[i] = priority[j];
				priority[j] = t;
				order[i] = order[j];
				order[j] = r;
			}
		}
	}
	for (i = 0; i < group_count; i++)
	{
		gint root = order[i];
		gint mcount = 0, ocount = 0, dx = 0, dy = 0;
		gboolean needs = FALSE, has_player = FALSE;
		gint k;

		for (j = 0; j < n; j++)
			if (input->windows[j].present && parent[j] == root)
			{
				members[mcount++] = j;
				if (!results[j].accessible_before)
					needs = TRUE;
				if (input->windows[j].role ==
				    WINDOW_RECOVERY_ROLE_PLAYER)
					has_player = TRUE;
			}
		if (!needs)
			continue;
		for (j = 0; j < n; j++)
			if (input->windows[j].present && parent[j] != root)
				obstacles[ocount++] = results[j].rect;
		if (!window_recovery_feasible(members, mcount,
					      input->windows, obstacles,
					      ocount, input->workareas,
					      input->workarea_count, &dx, &dy) &&
		    !window_recovery_oversized(members, mcount,
					       input->windows, obstacles,
					       ocount, input->workareas,
					       input->workarea_count,
					       has_player, &dx, &dy))
			continue;
		if (dx == 0 && dy == 0)
			continue;
		for (k = 0; k < mcount; k++)
		{
			gint idx = members[k];

			results[idx].rect.x += dx;
			results[idx].rect.y += dy;
			results[idx].moved = TRUE;
		}
	}
	g_free(parent);
	g_free(members);
	g_free(priority);
	g_free(order);
	g_free(obstacles);
}

void window_recovery_decide(const WindowRecoveryInput *input,
			    const WindowRecoverySaved *saved,
			    WindowRecoveryResult *results)
{
	gint *parent;
	gint n, i, j;

	window_recovery_plan(input, results);
	n = input->count;
	if (n <= 0)
		return;
	parent = g_new(gint, n);
	for (i = 0; i < n; i++)
		parent[i] = i;
	for (i = 0; i < n; i++)
	{
		if (!input->windows[i].present)
			continue;
		for (j = i + 1; j < n; j++)
		{
			gint ri = i, rj = j;

			if (!input->windows[j].present ||
			    !window_rects_touch(
				    &input->windows[i].rect,
				    &input->windows[j].rect))
				continue;
			while (parent[ri] != ri)
				ri = parent[ri];
			while (parent[rj] != rj)
				rj = parent[rj];
			if (ri != rj)
				parent[rj] = ri;
		}
	}
	for (i = 0; i < n; i++)
	{
		gint root = i;

		while (parent[root] != root)
			root = parent[root];
		parent[i] = root;
	}
	for (i = 0; i < n; i++)
	{
		gboolean any_moved = FALSE, all_saved = TRUE;
		gboolean have_offset = FALSE;
		gint group, base_dx = 0, base_dy = 0;

		if (!input->windows[i].present || parent[i] != i)
			continue;
		group = i;
		for (j = 0; j < n; j++)
		{
			const WindowRecoveryWindow *win = &input->windows[j];
			gint dx, dy;

			if (!win->present || parent[j] != group)
				continue;
			if (results[j].moved)
			{
				any_moved = TRUE;
				if (!saved || !saved[j].has_recovery)
				{
					all_saved = FALSE;
					continue;
				}
				dx = saved[j].x - win->rect.x;
				dy = saved[j].y - win->rect.y;
				if (!have_offset)
				{
					base_dx = dx;
					base_dy = dy;
					have_offset = TRUE;
				}
				else if (dx != base_dx || dy != base_dy)
					all_saved = FALSE;
				if (!window_recovery_accessible_at(
					    win, dx, dy, input->workareas,
					    input->workarea_count))
					all_saved = FALSE;
			}
		}
		if (!any_moved)
			continue;
		if (all_saved)
		{
			for (j = 0; j < n && all_saved; j++)
			{
				WindowRect saved_rect;
				gint k;

				if (!input->windows[j].present ||
				    parent[j] != group || !results[j].moved)
					continue;
				saved_rect = input->windows[j].rect;
				saved_rect.x = saved[j].x;
				saved_rect.y = saved[j].y;
				for (k = 0; k < n; k++)
				{
					const WindowRect *other;

					if (!input->windows[k].present ||
					    parent[k] == group)
						continue;
					other = &results[k].rect;
					if ((saved_rect.x <
					     other->x + other->width &&
					     other->x < saved_rect.x +
					     saved_rect.width &&
					     saved_rect.y <
					     other->y + other->height &&
					     other->y < saved_rect.y +
					     saved_rect.height) ||
					    window_rects_touch(&saved_rect,
							       other))
					{
						all_saved = FALSE;
						break;
					}
				}
			}
		}
		for (j = 0; j < n; j++)
		{
			if (!input->windows[j].present ||
			    parent[j] != group)
				continue;
			if (!results[j].moved)
				continue;
			if (all_saved)
			{
				results[j].rect.x = saved[j].x;
				results[j].rect.y = saved[j].y;
			}
			results[j].has_recovery = TRUE;
			results[j].recovery = results[j].rect;
			results[j].moved =
				results[j].rect.x !=
					input->windows[j].rect.x ||
				results[j].rect.y !=
					input->windows[j].rect.y;
		}
	}
	g_free(parent);
}
