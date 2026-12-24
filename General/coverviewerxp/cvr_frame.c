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
			    GdkRectangle *close)
{
	maximize->x = width - 19;
	maximize->y = 0;
	maximize->width = 9;
	maximize->height = 13;
	close->x = width - 10;
	close->y = 0;
	close->width = 9;
	close->height = 13;
}

CvrHit cvr_frame_hit(gint x, gint y, gint width, gint height,
		     gboolean skinned)
{
	CvrHit hit = { CVR_HIT_NONE, 0 };
	GdkRectangle maximize, close, grip;

	if (!skinned)
		return hit;
	cvr_frame_corner_rects(width, &maximize, &close);
	if (gdk_rectangle_contains_point(&maximize, x, y))
		hit.kind = CVR_HIT_MAXIMIZE;
	else if (gdk_rectangle_contains_point(&close, x, y))
		hit.kind = CVR_HIT_CLOSE;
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

static gint snap_step(gint value, gint base, gint step)
{
	gint offset = value - base;
	gint units = offset >= 0 ? offset / step :
		-((-offset + step - 1) / step);

	return base + units * step;
}

void cvr_frame_resize_from(gint start_width, gint start_height, gdouble dx,
			   gdouble dy, gboolean stepped, gint *width,
			   gint *height)
{
	gint w = start_width + (gint) dx;
	gint h = start_height + (gint) dy;

	if (stepped)
	{
		w = snap_step(w, CVR_MIN_WIDTH, CVR_WIDTH_STEP);
		h = snap_step(h, CVR_MIN_HEIGHT, CVR_HEIGHT_STEP);
	}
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

/* Extract at 1:1 so fractional scaling cannot sample pledit separators. */
static void paint_tile(cairo_t *cr, gint sx, gint sy, gint tw, gint th,
		       gint x, gint y, gint width, gint height)
{
	cairo_surface_t *tile = cairo_image_surface_create(
		CAIRO_FORMAT_ARGB32, tw, th);
	cairo_t *tc = cairo_create(tile);

	skin_draw_pixmap(tc, SKIN_PLEDIT, sx, sy, 0, 0, tw, th);
	cairo_destroy(tc);
	cairo_set_source_surface(cr, tile, x, y);
	cairo_surface_destroy(tile);
	cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_REPEAT);
	cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
	cairo_rectangle(cr, x, y, width, height);
	cairo_fill(cr);
}

void cvr_frame_paint(cairo_t *cr, gint width, gint height)
{
	const gint left = CVR_FRAME_LEFT, right = CVR_FRAME_RIGHT;
	const gint end = width - right, bottom = height - 38;

	cairo_save(cr);
	cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
	paint_tile(cr, 0, 0, 25, 20, 0, 0, 25, 20);
	paint_tile(cr, 127, 0, 25, 20, 25, 0, width - 50, 20);
	paint_tile(cr, 153, 0, 25, 20, width - 25, 0, 25, 20);
	paint_tile(cr, 0, 42, left, 29, 0, 20, left, bottom - 20);
	paint_tile(cr, 32, 42, right, 29, end, 20, right, bottom - 20);
	/* Keep the bevel at the tile edge, clear of decorative artwork. */
	paint_tile(cr, 0, 72, left, 38, 0, bottom, left, 38);
	paint_tile(cr, 179, 0, 2, 38, left, bottom, end - left, 38);
	paint_tile(cr, 257, 72, right, 38, end, bottom, right, 38);
	cairo_restore(cr);
}

void cvr_frame_tiles_clear(CvrState *st)
{
	guint i;

	if (!st)
		return;
	for (i = 0; i < G_N_ELEMENTS(st->frame_tiles); i++)
		g_clear_pointer(&st->frame_tiles[i], cairo_surface_destroy);
	st->frame_tiles_skin = NULL;
	st->frame_tiles_skin_id = 0;
	st->frame_tiles_skin_scale = 0;
}

void cvr_frame_paint_cached(CvrState *st, cairo_t *cr, gint width, gint height)
{
	const gint left = CVR_FRAME_LEFT, right = CVR_FRAME_RIGHT;
	const gint end = width - right, bottom = height - 38;
	static const struct { gint sx, sy, tw, th; } crops[8] = {
		{ 0, 0, 25, 20 }, { 127, 0, 25, 20 }, { 153, 0, 25, 20 },
		{ 0, 42, 11, 29 }, { 32, 42, 19, 29 }, { 0, 72, 11, 38 },
		{ 179, 0, 2, 38 }, { 257, 72, 19, 38 }
	};
	gint dx[8] = { 0, 25, width - 25, 0, end, 0, left, end };
	gint dy[8] = { 0, 0, 0, 20, 20, bottom, bottom, bottom };
	gint dw[8] = { 25, width - 50, 25, left, right, left, end - left, right };
	gint dh[8] = { 20, 20, 20, bottom - 20, bottom - 20, 38, 38, 38 };
	gint skin_id = skin ? skin_get_id() : 0;
	gint skin_scale = cvr_window_skin_scale(st);
	guint i;

	if (!st || width <= 0 || height <= 0)
		return;
	if (st->frame_tiles[0] &&
	    (st->frame_tiles_skin != skin ||
	     st->frame_tiles_skin_id != skin_id ||
	     st->frame_tiles_skin_scale != skin_scale))
		cvr_frame_tiles_clear(st);

	cairo_save(cr);
	cairo_set_antialias(cr, CAIRO_ANTIALIAS_NONE);
	for (i = 0; i < G_N_ELEMENTS(crops); i++)
	{
		if (!st->frame_tiles[i])
		{
			cairo_surface_t *tile = cairo_image_surface_create(
				CAIRO_FORMAT_ARGB32, crops[i].tw, crops[i].th);
			cairo_t *tc = cairo_create(tile);

			skin_draw_pixmap(tc, SKIN_PLEDIT, crops[i].sx, crops[i].sy,
					 0, 0, crops[i].tw, crops[i].th);
			cairo_destroy(tc);
			st->frame_tiles[i] = tile;
		}
		cairo_set_source_surface(cr, st->frame_tiles[i], dx[i], dy[i]);
		cairo_pattern_set_extend(cairo_get_source(cr), CAIRO_EXTEND_REPEAT);
		cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
		cairo_rectangle(cr, dx[i], dy[i], dw[i], dh[i]);
		cairo_fill(cr);
	}
	st->frame_tiles_skin = skin;
	st->frame_tiles_skin_id = skin_id;
	st->frame_tiles_skin_scale = skin_scale;
	cairo_restore(cr);
}
