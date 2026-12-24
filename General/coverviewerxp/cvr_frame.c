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

#include "xmms/skin.h"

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
	if (gdk_rectangle_contains_point(&maximize, x, y))
		hit.kind = CVR_HIT_MAXIMIZE;
	else if (gdk_rectangle_contains_point(&restore, x, y))
		hit.kind = CVR_HIT_RESTORE;
	else
	{
		grip = (GdkRectangle){ width - CVR_GRIP_SIZE,
				       height - CVR_GRIP_SIZE,
				       CVR_GRIP_SIZE, CVR_GRIP_SIZE };
		if (gdk_rectangle_contains_point(&grip, x, y))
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

/* The pledit sprites carry baked-in artwork at the filler tile offsets, so
 * the middle gap of the bottom band is filled by stretching the two edge
 * columns the skin author drew to meet at width 275, cross-faded across
 * the gap. */
void cvr_frame_paint_gap(cairo_t *cr, gint width, gint bottom_y)
{
	const gint gap_x = 125, gap_w = width - 275;
	cairo_surface_t *edge;
	cairo_t *ec;
	cairo_pattern_t *src, *fade;
	gint col;

	for (col = 0; col < 2; col++)
	{
		edge = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 38);
		ec = cairo_create(edge);
		skin_draw_pixmap(ec, SKIN_PLEDIT, col == 0 ? 124 : 126, 72,
				 0, 0, 1, 38);
		cairo_destroy(ec);

		cairo_save(cr);
		cairo_translate(cr, gap_x, bottom_y);
		cairo_scale(cr, gap_w, 1);
		src = cairo_pattern_create_for_surface(edge);
		cairo_pattern_set_filter(src, CAIRO_FILTER_NEAREST);
		cairo_set_source(cr, src);
		cairo_pattern_destroy(src);
		cairo_surface_destroy(edge);
		if (col == 0)
		{
			cairo_paint(cr);
		}
		else
		{
			fade = cairo_pattern_create_linear(0, 0, 1, 0);
			cairo_pattern_add_color_stop_rgba(fade, 0,
							  0, 0, 0, 0);
			cairo_pattern_add_color_stop_rgba(fade, 1,
							  0, 0, 0, 1);
			cairo_mask(cr, fade);
			cairo_pattern_destroy(fade);
		}
		cairo_restore(cr);
	}
}
