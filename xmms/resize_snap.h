/* Resize snapping geometry for skinned window grips.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef XMMS_RESIZE_SNAP_H
#define XMMS_RESIZE_SNAP_H

#include <glib.h>

typedef struct
{
	gint x, y, width, height;
} ResizeSnapRect;

typedef struct
{
	gint min_size;
	gint step_base;
	gint step;
} ResizeSnapAxis;

typedef enum
{
	RESIZE_SNAP_AXIS_WIDTH,
	RESIZE_SNAP_AXIS_HEIGHT
} ResizeSnapAxisKind;

typedef struct
{
	gint dx, dy;
} ResizeSnapShift;

gint resize_snap_edge(const ResizeSnapRect *targets, guint n_targets,
		      ResizeSnapAxisKind axis, gint candidate_edge,
		      gint snap_distance);
gint resize_snap_resolve_axis(const ResizeSnapRect *targets, guint n_targets,
			      gboolean snap_enabled, gint snap_distance,
			      ResizeSnapAxisKind axis, gint scale,
			      gint origin_px, gdouble raw_size_skin,
			      gdouble start_size_skin,
			      const ResizeSnapAxis *spec,
			      gboolean stepped);
void resize_snap_shift_neighbors(const ResizeSnapRect *old_self,
				 const ResizeSnapRect *new_self,
				 const ResizeSnapRect *others,
				 guint n_others,
				 ResizeSnapShift *shifts);

#endif
