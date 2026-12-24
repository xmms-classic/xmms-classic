/*
 * CoverViewerXP plugin for XMMS Classic
 * Copyright (C) 2026 XMMS Classic contributors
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
#include "cvr_scale.h"

#include <math.h>

void cvr_skin_size_from_widget(gint widget_w, gint widget_h, gdouble lscale,
			       gint *skin_w, gint *skin_h)
{
	if (lscale <= 0)
		lscale = 1.0;
	*skin_w = MAX(1, (gint) (widget_w / lscale + 0.5));
	*skin_h = MAX(1, (gint) (widget_h / lscale + 0.5));
}

void cvr_skin_point_from_widget(gdouble x, gdouble y, gdouble lscale,
				gdouble *sx, gdouble *sy)
{
	if (lscale <= 0)
		lscale = 1.0;
	*sx = x / lscale;
	*sy = y / lscale;
}

void cvr_cover_dest_rect(const CvrLayout *l, gint src_w, gint src_h,
			 gboolean preserve_ratio, gint *dx, gint *dy,
			 gint *dw, gint *dh)
{
	gint w = l->cover_w, h = l->cover_h, tw = w, th = h;

	if (preserve_ratio && src_w > 0 && src_h > 0)
	{
		gdouble sx = (gdouble) (w - 8) / src_w;
		gdouble sy = (gdouble) (h - 8) / src_h;
		gdouble scale = sx < sy ? sx : sy;

		tw = MAX(1, (gint) (src_w * scale));
		th = MAX(1, (gint) (src_h * scale));
	}
	*dx = l->cover_x + (w - tw) / 2;
	*dy = l->cover_y + (h - th) / 2;
	*dw = tw;
	*dh = th;
}

static void widget_clip_skin_rect(cairo_t *cr, gdouble lscale,
				  gint *x, gint *y, gint *w, gint *h)
{
	gdouble x0, y0, x1, y1;

	cairo_clip_extents(cr, &x0, &y0, &x1, &y1);
	*x = (gint) floor(x0 / lscale);
	*y = (gint) floor(y0 / lscale);
	*w = MAX(0, (gint) ceil(x1 / lscale) - *x);
	*h = MAX(0, (gint) ceil(y1 / lscale) - *y);
}

void cvr_paint_backing(CvrState *st, cairo_t *cr, gint widget_w, gint widget_h,
		       gdouble lscale, gdouble phys_scale)
{
	cairo_t *bcr;
	gint skin_w, skin_h, rx = 0, ry = 0, rw = 0, rh = 0;
	gboolean full_paint, cover_all;

	if (!st || !cr || widget_w <= 0 || widget_h <= 0)
		return;
	if (lscale <= 0)
		lscale = 1.0;
	if (!st->paint_backing || st->paint_backing_w != widget_w ||
	    st->paint_backing_h != widget_h)
	{
		g_clear_pointer(&st->paint_backing, cairo_surface_destroy);
		st->paint_backing = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
							      widget_w, widget_h);
		st->paint_backing_w = widget_w;
		st->paint_backing_h = widget_h;
		st->paint_backing_valid = FALSE;
	}
	full_paint = st->redraw_full_pending || !st->paint_backing_valid;
	widget_clip_skin_rect(cr, lscale, &rx, &ry, &rw, &rh);
	if (!full_paint && st->redraw_area_pending)
	{
		gint ax = (gint) floor(st->redraw_area.x / lscale);
		gint ay = (gint) floor(st->redraw_area.y / lscale);
		gint ax1 = (gint) ceil((st->redraw_area.x + st->redraw_area.width) / lscale);
		gint ay1 = (gint) ceil((st->redraw_area.y + st->redraw_area.height) / lscale);
		GdkRectangle a = { ax, ay, MAX(0, ax1 - ax), MAX(0, ay1 - ay) };
		GdkRectangle b = { rx, ry, rw, rh };
		GdkRectangle out;

		if (gdk_rectangle_intersect(&a, &b, &out))
		{
			rx = out.x;
			ry = out.y;
			rw = out.width;
			rh = out.height;
		}
		else
		{
			rw = 0;
			rh = 0;
		}
	}
	cover_all = full_paint && rw > 0 && rh > 0 &&
		rx * lscale <= 0.5 && ry * lscale <= 0.5 &&
		(rx + rw) * lscale >= widget_w - 0.5 &&
		(ry + rh) * lscale >= widget_h - 0.5;

	cvr_skin_size_from_widget(widget_w, widget_h, lscale, &skin_w, &skin_h);
	bcr = cairo_create(st->paint_backing);
	cairo_save(bcr);
	cairo_scale(bcr, lscale, lscale);
	if (rw > 0 && rh > 0)
	{
		cairo_rectangle(bcr, rx, ry, rw, rh);
		cairo_clip(bcr);
		cvr_draw_paint_chrome(st, bcr, skin_w, skin_h);
		cvr_draw_paint_interior(st, bcr, skin_w, skin_h, phys_scale);
	}
	cairo_restore(bcr);
	cairo_destroy(bcr);

	st->redraw_full_pending = FALSE;
	st->redraw_area_pending = FALSE;
	if (cover_all)
		st->paint_backing_valid = TRUE;

	cairo_save(cr);
	cairo_set_source_surface(cr, st->paint_backing, 0, 0);
	cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
	cairo_paint(cr);
	cairo_restore(cr);
}

void cvr_draw_paint_scaled(CvrState *st, cairo_t *cr, gint widget_w,
			   gint widget_h, gdouble lscale, gdouble phys_scale)
{
	cvr_paint_backing(st, cr, widget_w, widget_h, lscale, phys_scale);
}
