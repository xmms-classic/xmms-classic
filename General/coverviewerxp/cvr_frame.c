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
#include "cvr_frame.h"

static gboolean frame_rect_has(const GdkRectangle *r, gint x, gint y)
{
	return x >= r->x && x < r->x + r->width &&
	       y >= r->y && y < r->y + r->height;
}

void cvr_frame_corner_rects(gint width, GdkRectangle *maximize,
			    GdkRectangle *restore)
{
	maximize->x = width - 19;
	maximize->y = 0;
	maximize->width = 9;
	maximize->height = 13;
	restore->x = width - 10;
	restore->y = 0;
	restore->width = 9;
	restore->height = 13;
}

CvrHit cvr_frame_hit(gint x, gint y, gint width, gint height,
		     gboolean skinned)
{
	CvrHit hit = { CVR_HIT_NONE, 0 };
	GdkRectangle maximize, restore, grip;

	if (!skinned)
		return hit;
	cvr_frame_corner_rects(width, &maximize, &restore);
	if (frame_rect_has(&maximize, x, y))
		hit.kind = CVR_HIT_MAXIMIZE;
	else if (frame_rect_has(&restore, x, y))
		hit.kind = CVR_HIT_RESTORE;
	else
	{
		grip = (GdkRectangle){ width - CVR_GRIP_SIZE,
				       height - CVR_GRIP_SIZE,
				       CVR_GRIP_SIZE, CVR_GRIP_SIZE };
		if (frame_rect_has(&grip, x, y))
			hit.kind = CVR_HIT_RESIZE;
	}
	return hit;
}

gboolean cvr_frame_drag_zone(gint y, const CvrLayout *layout)
{
	return y >= 0 && y < layout->frame_top + layout->title_h;
}

void cvr_frame_clamp_size(gint *width, gint *height)
{
	if (*width < CVR_MIN_WIDTH)
		*width = CVR_MIN_WIDTH;
	if (*height < CVR_MIN_HEIGHT)
		*height = CVR_MIN_HEIGHT;
}

void cvr_frame_resize_from(gint start_width, gint start_height, gdouble dx,
			   gdouble dy, gint *width, gint *height)
{
	gint w = start_width + (gint) dx;
	gint h = start_height + (gint) dy;

	cvr_frame_clamp_size(&w, &h);
	*width = w;
	*height = h;
}

void cvr_frame_maximize(CvrFrameSize *size, gint width, gint height)
{
	if (!size->maximized && width > 0 && height > 0)
	{
		size->saved_width = width;
		size->saved_height = height;
	}
	size->maximized = TRUE;
}

void cvr_frame_restore(CvrFrameSize *size, gint *width, gint *height)
{
	gint w = size->saved_width > 0 ? size->saved_width :
					 CVR_RESTORE_WIDTH;
	gint h = size->saved_height > 0 ? size->saved_height :
					  CVR_RESTORE_HEIGHT;

	cvr_frame_clamp_size(&w, &h);
	*width = w;
	*height = h;
	size->maximized = FALSE;
}
