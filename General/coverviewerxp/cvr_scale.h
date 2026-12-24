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
#ifndef COVERVIEWERXP_CVR_SCALE_H
#define COVERVIEWERXP_CVR_SCALE_H

#include "cvr_draw.h"

void cvr_skin_size_from_widget(gint widget_w, gint widget_h, gdouble lscale,
			       gint *skin_w, gint *skin_h);
void cvr_skin_point_from_widget(gdouble x, gdouble y, gdouble lscale,
				gdouble *sx, gdouble *sy);
void cvr_cover_dest_rect(const CvrLayout *l, gint src_w, gint src_h,
			 gboolean preserve_ratio, gint *dx, gint *dy,
			 gint *dw, gint *dh);
void cvr_paint_backing(CvrState *st, cairo_t *cr, gint widget_w, gint widget_h,
		       gdouble lscale, gdouble phys_scale);
void cvr_draw_paint_scaled(CvrState *st, cairo_t *cr, gint widget_w,
			   gint widget_h, gdouble lscale, gdouble phys_scale);

#endif
