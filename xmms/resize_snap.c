/* Resize snapping geometry for skinned window grips.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "resize_snap.h"

static gint round_nearest(gdouble value)
{
	return (gint) (value >= 0 ? value + 0.5 : value - 0.5);
}

static gint snap_step_floor(gint value, gint base, gint step)
{
	gint offset = value - base;
	gint units;

	if (step <= 0)
		return value;
	units = offset >= 0 ? offset / step :
		-((-offset + step - 1) / step);
	return base + units * step;
}

gint resize_snap_edge(const ResizeSnapRect *targets, guint n_targets,
		      ResizeSnapAxisKind axis, gint candidate_edge,
		      gint snap_distance)
{
	gint best = -1;
	gint best_dist = G_MAXINT;
	guint i;

	if (snap_distance <= 0 || !targets)
		return -1;
	for (i = 0; i < n_targets; i++)
	{
		const ResizeSnapRect *rect = &targets[i];
		gint edges[2];

		if (axis == RESIZE_SNAP_AXIS_WIDTH)
		{
			edges[0] = rect->x;
			edges[1] = rect->x + rect->width;
		}
		else
		{
			edges[0] = rect->y;
			edges[1] = rect->y + rect->height;
		}
		for (gint k = 0; k < 2; k++)
		{
			gint dist = ABS(candidate_edge - edges[k]);

			if (dist <= snap_distance && dist < best_dist)
			{
				best = edges[k];
				best_dist = dist;
			}
		}
	}
	return best;
}

gint resize_snap_resolve_axis(const ResizeSnapRect *targets, guint n_targets,
			      gboolean snap_enabled, gint snap_distance,
			      ResizeSnapAxisKind axis, gint scale,
			      gint origin_px, gdouble raw_size_skin,
			      gdouble start_size_skin,
			      const ResizeSnapAxis *spec,
			      gboolean stepped)
{
	gdouble delta = raw_size_skin - start_size_skin;
	gboolean snapped = FALSE;
	gint size;

	if (scale <= 0)
		scale = 1;
	if (delta == 0.0)
		size = (gint) start_size_skin;
	else
	{
		if (snap_enabled && snap_distance > 0)
		{
			gint candidate_edge = round_nearest(
				origin_px + raw_size_skin * scale);
			gint target = resize_snap_edge(
				targets, n_targets, axis, candidate_edge,
				snap_distance);

			if (target >= 0)
			{
				size = round_nearest(
					(gdouble) (target - origin_px) / scale);
				snapped = TRUE;
			}
		}
		if (!snapped)
		{
			gint value = (gint) start_size_skin + (gint) delta;

			if (stepped)
				value = snap_step_floor(value, spec->step_base,
							spec->step);
			size = value;
		}
	}
	if (spec && spec->min_size > 0 && size < spec->min_size)
		size = spec->min_size;
	return size;
}

static gboolean ranges_overlap(gint a_start, gint a_end,
			       gint b_start, gint b_end)
{
	return a_start < b_end && b_start < a_end;
}

void resize_snap_shift_neighbors(const ResizeSnapRect *old_self,
				 const ResizeSnapRect *new_self,
				 const ResizeSnapRect *others,
				 guint n_others,
				 ResizeSnapShift *shifts)
{
	gint old_right, new_right, old_bottom, new_bottom;
	guint i;

	if (!old_self || !new_self || !shifts)
		return;
	old_right = old_self->x + old_self->width;
	new_right = new_self->x + new_self->width;
	old_bottom = old_self->y + old_self->height;
	new_bottom = new_self->y + new_self->height;
	for (i = 0; i < n_others; i++)
	{
		const ResizeSnapRect *o = &others[i];
		gint support = new_bottom;
		gboolean attached = FALSE;
		guint j;

		shifts[i] = (ResizeSnapShift) { 0, 0 };
		if (!o || o->width <= 0 || o->height <= 0)
			continue;
		if (o->x >= old_right && new_right > o->x &&
		    ranges_overlap(o->y, o->y + o->height,
				   old_self->y, old_self->y + old_self->height))
		{
			shifts[i].dx = new_right - o->x;
			continue;
		}
		if (!ranges_overlap(o->x, o->x + o->width,
				    old_self->x, old_self->x + old_self->width) ||
		    o->y < old_bottom)
			continue;
		if (o->y == old_bottom || new_bottom > o->y)
			attached = TRUE;
		for (j = 0; j < n_others; j++)
		{
			const ResizeSnapRect *p = &others[j];
			gint p_bottom;

			if (j == i || !p || p->width <= 0 || p->height <= 0)
				continue;
			p_bottom = p->y + p->height;
			if (p_bottom > o->y ||
			    !ranges_overlap(p->x, p->x + p->width,
					    o->x, o->x + o->width))
				continue;
			if (p_bottom == o->y)
				attached = TRUE;
			if (p_bottom > support)
				support = p_bottom;
		}
		if (attached)
			shifts[i].dy = support - o->y;
	}
}
