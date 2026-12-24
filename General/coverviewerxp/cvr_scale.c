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

void cvr_draw_paint_scaled(CvrState *st, cairo_t *cr, gint widget_w,
			   gint widget_h, gdouble lscale, gdouble phys_scale)
{
	gint skin_w, skin_h;
	cairo_surface_t *chrome;
	cairo_t *ccr;

	if (lscale <= 0)
		lscale = 1.0;
	cvr_skin_size_from_widget(widget_w, widget_h, lscale, &skin_w, &skin_h);
	chrome = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, skin_w, skin_h);
	ccr = cairo_create(chrome);
	cvr_draw_paint_chrome(st, ccr, skin_w, skin_h);
	cairo_destroy(ccr);

	cairo_save(cr);
	cairo_scale(cr, lscale, lscale);
	cairo_set_source_surface(cr, chrome, 0, 0);
	cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
	cairo_paint(cr);
	cairo_restore(cr);
	cairo_surface_destroy(chrome);

	cairo_save(cr);
	cairo_scale(cr, lscale, lscale);
	cvr_draw_paint_interior(st, cr, skin_w, skin_h, phys_scale);
	cairo_restore(cr);
}
