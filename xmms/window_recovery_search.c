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

typedef struct
{
	gboolean valid;
	gboolean touch;
	gboolean overlap;
	gint64 dist2;
	gint dx, dy;
}
OffsetScore;

typedef struct
{
	OffsetScore score;
	gint player_ok;
	gint accessible_count;
}
FallbackScore;

static gint rect_overlap(gint a0, gint a1, gint b0, gint b1)
{
	gint lo = MAX(a0, b0);
	gint hi = MIN(a1, b1);

	return hi > lo ? hi - lo : 0;
}

gboolean window_recovery_rects_touch(const WindowRect *a, const WindowRect *b)
{
	gboolean touch_x = a->x + a->width == b->x ||
		b->x + b->width == a->x;
	gboolean touch_y = a->y + a->height == b->y ||
		b->y + b->height == a->y;
	gboolean overlap_x = a->x <= b->x + b->width &&
		b->x <= a->x + a->width;
	gboolean overlap_y = a->y <= b->y + b->height &&
		b->y <= a->y + a->height;

	return (touch_x && overlap_y) || (touch_y && overlap_x);
}

static gboolean rects_overlap(const WindowRect *a, const WindowRect *b)
{
	return a->x < b->x + b->width && b->x < a->x + a->width &&
		a->y < b->y + b->height && b->y < a->y + a->height;
}

static WindowRect window_drag_at(const WindowRecoveryWindow *win,
				 gint dx, gint dy)
{
	WindowRect drag = win->drag_region;

	drag.x += dx;
	drag.y += dy;
	return drag;
}

gboolean window_recovery_accessible_at(const WindowRecoveryWindow *win,
				       gint dx, gint dy,
				       const WindowRect *workareas,
				       gint workarea_count)
{
	WindowRect drag;
	gint scale = MAX(win->scale, 1);
	gint min_width = WINDOW_RECOVERY_MIN_DRAG_WIDTH * scale;
	gint min_height;
	gint i;

	if (!win->present || !workareas || workarea_count <= 0 ||
	    win->titlebar_height <= 0 || win->drag_region.width <= 0)
		return FALSE;
	min_height = (win->titlebar_height + 1) / 2;
	if (win->drag_region.height < min_height ||
	    win->drag_region.width < min_width)
		return FALSE;
	drag = window_drag_at(win, dx, dy);
	for (i = 0; i < workarea_count; i++)
	{
		const WindowRect *wa = &workareas[i];

		if (wa->width <= 0 || wa->height <= 0)
			continue;
		if (rect_overlap(drag.x, drag.x + drag.width,
				 wa->x, wa->x + wa->width) >= min_width &&
		    rect_overlap(drag.y, drag.y + drag.height,
				 wa->y, wa->y + wa->height) >= min_height)
			return TRUE;
	}
	return FALSE;
}

static gboolean member_bounds(const WindowRecoveryWindow *win,
			      const WindowRect *wa, WindowRecoverySpan *dx,
			      WindowRecoverySpan *dy)
{
	gint scale = MAX(win->scale, 1);
	gint req_w = WINDOW_RECOVERY_MIN_DRAG_WIDTH * scale;
	gint req_h;
	WindowRect *d = &win->drag_region;

	if (d->width < req_w || win->titlebar_height <= 0)
		return FALSE;
	req_h = (win->titlebar_height + 1) / 2;
	if (d->height < req_h)
		return FALSE;
	dx->lo = wa->x + req_w - (d->x + d->width);
	dx->hi = wa->x + wa->width - req_w - d->x;
	dy->lo = wa->y + req_h - (d->y + d->height);
	dy->hi = wa->y + wa->height - req_h - d->y;
	return dx->lo <= dx->hi && dy->lo <= dy->hi;
}

static gboolean group_feasible(const gint *members, gint mcount,
			       const WindowRecoveryWindow *windows,
			       const WindowRect *wa, WindowRecoverySpan *dx,
			       WindowRecoverySpan *dy)
{
	gint i;

	dx->lo = G_MININT / 2;
	dx->hi = G_MAXINT / 2;
	dy->lo = G_MININT / 2;
	dy->hi = G_MAXINT / 2;
	for (i = 0; i < mcount; i++)
	{
		WindowRecoverySpan mx, my;

		if (!member_bounds(&windows[members[i]], wa, &mx, &my))
			return FALSE;
		dx->lo = MAX(dx->lo, mx.lo);
		dx->hi = MIN(dx->hi, mx.hi);
		dy->lo = MAX(dy->lo, my.lo);
		dy->hi = MIN(dy->hi, my.hi);
	}
	return dx->lo <= dx->hi && dy->lo <= dy->hi;
}

static void add_candidate(GArray *list, gint lo, gint hi, gint value)
{
	if (value < lo || value > hi)
		return;
	g_array_append_val(list, value);
}

static void add_obstacle_alignments(GArray *list, gboolean x_axis,
				    gint lo, gint hi,
				    const gint *members, gint mcount,
				    const WindowRecoveryWindow *windows,
				    const WindowRect *obstacles, gint ocount)
{
	gint i, j;

	for (i = 0; i < mcount; i++)
	{
		const WindowRect *m = &windows[members[i]].rect;

		for (j = 0; j < ocount; j++)
		{
			const WindowRect *o = &obstacles[j];
			gint v1, v2;

			if (x_axis)
			{
				v1 = o->x - (m->x + m->width);
				v2 = o->x + o->width - m->x;
			}
			else
			{
				v1 = o->y - (m->y + m->height);
				v2 = o->y + o->height - m->y;
			}
			add_candidate(list, lo, hi, v1 - 1);
			add_candidate(list, lo, hi, v1);
			add_candidate(list, lo, hi, v1 + 1);
			add_candidate(list, lo, hi, v2 - 1);
			add_candidate(list, lo, hi, v2);
			add_candidate(list, lo, hi, v2 + 1);
		}
	}
}

static gint compare_ints(gconstpointer a, gconstpointer b)
{
	gint av = *(const gint *) a;
	gint bv = *(const gint *) b;

	return (av > bv) - (av < bv);
}

static void finalize_candidates(GArray *list)
{
	guint i, out = 0;
	gint *data;

	if (list->len < 2)
		return;
	g_array_sort(list, compare_ints);
	data = (gint *) list->data;
	for (i = 0; i < list->len; i++)
		if (out == 0 || data[i] != data[out - 1])
			data[out++] = data[i];
	list->len = out;
}

static OffsetScore score_offset(const gint *members, gint mcount,
				const WindowRecoveryWindow *windows,
				const WindowRect *obstacles, gint ocount,
				gint dx, gint dy)
{
	OffsetScore score = { TRUE, FALSE, FALSE, 0, dx, dy };
	gint i, j;

	for (i = 0; i < mcount; i++)
	{
		WindowRect m = windows[members[i]].rect;

		m.x += dx;
		m.y += dy;
		for (j = 0; j < ocount; j++)
		{
			if (!score.overlap && rects_overlap(&m, &obstacles[j]))
				score.overlap = TRUE;
			if (!score.touch &&
			    window_recovery_rects_touch(&m, &obstacles[j]))
				score.touch = TRUE;
		}
	}
	score.dist2 = (gint64) dx * dx + (gint64) dy * dy;
	return score;
}

static gboolean better_offset(const OffsetScore *a, const OffsetScore *b)
{
	if (!a->valid)
		return FALSE;
	if (!b->valid)
		return TRUE;
	if (a->overlap != b->overlap)
		return !a->overlap;
	if (a->touch != b->touch)
		return !a->touch;
	if (a->dist2 != b->dist2)
		return a->dist2 < b->dist2;
	if (a->dy != b->dy)
		return a->dy < b->dy;
	return a->dx < b->dx;
}

static gboolean better_fallback(const FallbackScore *a, const FallbackScore *b)
{
	if (!a->score.valid)
		return FALSE;
	if (!b->score.valid)
		return TRUE;
	if (a->player_ok != b->player_ok)
		return a->player_ok > b->player_ok;
	if (a->accessible_count != b->accessible_count)
		return a->accessible_count > b->accessible_count;
	if (a->score.overlap != b->score.overlap)
		return !a->score.overlap;
	if (a->score.touch != b->score.touch)
		return !a->score.touch;
	if (a->score.dist2 != b->score.dist2)
		return a->score.dist2 < b->score.dist2;
	if (a->score.dy != b->score.dy)
		return a->score.dy < b->score.dy;
	return a->score.dx < b->score.dx;
}

static void build_span_candidates(GArray *list, WindowRecoverySpan span,
				  gboolean x_axis, const gint *members,
				  gint mcount,
				  const WindowRecoveryWindow *windows,
				  const WindowRect *obstacles, gint ocount)
{
	gint base = CLAMP(0, span.lo, span.hi);

	add_candidate(list, span.lo, span.hi, span.lo);
	add_candidate(list, span.lo, span.hi, span.lo + 1);
	add_candidate(list, span.lo, span.hi, span.hi);
	add_candidate(list, span.lo, span.hi, span.hi - 1);
	add_candidate(list, span.lo, span.hi, base);
	add_candidate(list, span.lo, span.hi, base - 1);
	add_candidate(list, span.lo, span.hi, base + 1);
	add_obstacle_alignments(list, x_axis, span.lo, span.hi,
				members, mcount, windows,
				obstacles, ocount);
	finalize_candidates(list);
}

gboolean window_recovery_feasible(const gint *members, gint mcount,
				  const WindowRecoveryWindow *windows,
				  const WindowRect *obstacles, gint ocount,
				  const WindowRect *workareas, gint wacount,
				  gint *out_dx, gint *out_dy)
{
	OffsetScore best = { 0 };
	gint w;

	for (w = 0; w < wacount; w++)
	{
		WindowRecoverySpan dx, dy;
		GArray *xs, *ys;
		guint i, j;

		if (!group_feasible(members, mcount, windows,
				    &workareas[w], &dx, &dy))
			continue;
		xs = g_array_new(FALSE, FALSE, sizeof (gint));
		ys = g_array_new(FALSE, FALSE, sizeof (gint));
		build_span_candidates(xs, dx, TRUE, members, mcount,
				      windows, obstacles, ocount);
		build_span_candidates(ys, dy, FALSE, members, mcount,
				      windows, obstacles, ocount);
		for (i = 0; i < xs->len; i++)
		{
			for (j = 0; j < ys->len; j++)
			{
				gint cx = g_array_index(xs, gint, i);
				gint cy = g_array_index(ys, gint, j);
				OffsetScore score = score_offset(
					members, mcount, windows,
					obstacles, ocount, cx, cy);

				if (better_offset(&score, &best))
					best = score;
			}
		}
		g_array_free(xs, TRUE);
		g_array_free(ys, TRUE);
	}
	if (!best.valid)
		return FALSE;
	*out_dx = best.dx;
	*out_dy = best.dy;
	return TRUE;
}

static void add_fallback_bounds(GArray *dxs, GArray *dys,
				const gint *members, gint mcount,
				const WindowRecoveryWindow *windows,
				const WindowRect *wa)
{
	gint i;
	gint zero = 0;

	g_array_append_val(dxs, zero);
	g_array_append_val(dys, zero);
	for (i = 0; i < mcount; i++)
	{
		WindowRecoverySpan sx, sy;

		if (!member_bounds(&windows[members[i]], wa, &sx, &sy))
			continue;
		g_array_append_val(dxs, sx.lo);
		g_array_append_val(dxs, sx.hi);
		g_array_append_val(dys, sy.lo);
		g_array_append_val(dys, sy.hi);
	}
}

gboolean window_recovery_oversized(const gint *members, gint mcount,
				   const WindowRecoveryWindow *windows,
				   const WindowRect *obstacles, gint ocount,
				   const WindowRect *workareas, gint wacount,
				   gboolean has_player,
				   gint *out_dx, gint *out_dy)
{
	FallbackScore best = { 0 };
	gint w;

	for (w = 0; w < wacount; w++)
	{
		GArray *xs = g_array_new(FALSE, FALSE, sizeof (gint));
		GArray *ys = g_array_new(FALSE, FALSE, sizeof (gint));
		guint i, j;

		add_fallback_bounds(xs, ys, members, mcount, windows,
				    &workareas[w]);
		add_obstacle_alignments(xs, TRUE, G_MININT / 2, G_MAXINT / 2,
					members, mcount, windows,
					obstacles, ocount);
		add_obstacle_alignments(ys, FALSE, G_MININT / 2, G_MAXINT / 2,
					members, mcount, windows,
					obstacles, ocount);
		finalize_candidates(xs);
		finalize_candidates(ys);
		for (i = 0; i < xs->len; i++)
		{
			for (j = 0; j < ys->len; j++)
			{
				gint cx = g_array_index(xs, gint, i);
				gint cy = g_array_index(ys, gint, j);
				FallbackScore cand;

				cand.score = score_offset(
					members, mcount, windows,
					obstacles, ocount, cx, cy);
				cand.player_ok = has_player ? 0 : 1;
				cand.accessible_count = 0;
				for (gint k = 0; k < mcount; k++)
				{
					const WindowRecoveryWindow *win =
						&windows[members[k]];
					gboolean ok =
						window_recovery_accessible_at(
							win, cx, cy,
							workareas, wacount);

					if (ok)
					{
						cand.accessible_count++;
						if (win->role ==
						    WINDOW_RECOVERY_ROLE_PLAYER)
							cand.player_ok = 1;
					}
				}
				if (better_fallback(&cand, &best))
					best = cand;
			}
		}
		g_array_free(xs, TRUE);
		g_array_free(ys, TRUE);
	}
	if (!best.score.valid)
		return FALSE;
	*out_dx = best.score.dx;
	*out_dy = best.score.dy;
	return TRUE;
}
