/* CoverViewerXP plugin for XMMS Classic
 * Copyright (C) 2026 XMMS Classic contributors
 * Based on XMMS CoverViewerXP by Eric "Caligari" Villani (2003-2004)
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */
#ifndef COVERVIEWERXP_CVR_FRAME_H
#define COVERVIEWERXP_CVR_FRAME_H

#include "cvr_draw.h"

#define CVR_GRIP_SIZE 15
#define CVR_MIN_WIDTH 250
#define CVR_MIN_HEIGHT 230
#define CVR_WIDTH_STEP 25
#define CVR_HEIGHT_STEP 29
#define CVR_RESTORE_WIDTH 275
#define CVR_RESTORE_HEIGHT 290

void cvr_frame_corner_rects(gint width, GdkRectangle *maximize,
			    GdkRectangle *close);
CvrHit cvr_frame_hit(gint x, gint y, gint width, gint height,
		     gboolean skinned);
gboolean cvr_frame_drag_zone(gint y, const CvrLayout *layout);
void cvr_frame_clamp_size(gint *width, gint *height);
void cvr_frame_paint(cairo_t *cr, gint width, gint height);
void cvr_frame_tiles_clear(CvrState *st);
void cvr_frame_paint_cached(CvrState *st, cairo_t *cr, gint width, gint height);
void cvr_frame_resize_from(gint start_width, gint start_height, gdouble dx,
			   gdouble dy, gboolean stepped, gint *width,
			   gint *height);
void cvr_frame_maximize(CvrFrameSize *size, gint width, gint height);
void cvr_frame_restore(CvrFrameSize *size, gint *width, gint *height);

#endif
