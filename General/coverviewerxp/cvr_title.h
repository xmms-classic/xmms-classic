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
#ifndef COVERVIEWERXP_CVR_TITLE_H
#define COVERVIEWERXP_CVR_TITLE_H

#include "cvr_draw.h"

#include "cvr_ui.h"

void cvr_title_draw_text(cairo_t *cr, const gchar *font, const gchar *text,
			 gint x, gint y, gint width, const GdkRGBA *color);
gint cvr_title_band_height(const gchar *font);
gint cvr_title_cycle_width(const gchar *font, const gchar *title);
void cvr_title_reset(CvrState *st);
gboolean cvr_title_advance(CvrState *st, gint width);
void cvr_title_paint(CvrState *st, cairo_t *cr, const CvrLayout *l,
		     gint width, const gchar *title, const GdkRGBA *fg);

#endif
