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
#ifndef COVERVIEWERXP_CVR_DIRTY_H
#define COVERVIEWERXP_CVR_DIRTY_H

#include "cvr_draw.h"

gboolean cvr_clip_intersects(cairo_t *cr, gint x, gint y, gint w, gint h);
gboolean cvr_title_dirty_rect(const CvrLayout *l, gint width,
			      GdkRectangle *out);
gint cvr_lyric_line_height(const gchar *font);
gint cvr_lyric_visible_rows(const CvrLayout *l, gint line_h);
gboolean cvr_lyric_row_rect(const CvrLayout *l, gint line_count,
			    gint lyrics_scroll, gint line_index,
			    gint line_h, GdkRectangle *out);
gboolean cvr_lyric_change_dirty_rect(const CvrState *st, const CvrLayout *l,
				     gint width, gboolean skinned,
				     gint old_active, gint old_scroll,
				     gint line_h, GdkRectangle *out);
gboolean cvr_chrome_clip_intersects(cairo_t *cr, const CvrLayout *l,
				    gint width, gint height,
				    gboolean skinned);
void cvr_dirty_rect_to_widget(const GdkRectangle *skin, gdouble lscale,
			      GdkRectangle *out);
void cvr_queue_title_redraw(CvrState *st);
void cvr_queue_lyric_redraw(CvrState *st, gint old_active, gint old_scroll);

#endif
