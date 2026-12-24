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
#ifndef COVERVIEWERXP_CVR_RESIZE_H
#define COVERVIEWERXP_CVR_RESIZE_H

#include "cvr_ui.h"

#define CVR_SETTLE_TIMEOUT_MS 120
#define CVR_PREREDUCE_FACTOR 2

void cvr_resize_begin(CvrState *st, gint start_w, gint start_h,
		      gdouble x, gdouble y);
void cvr_resize_target_from(CvrState *st, gdouble x, gdouble y,
			    gint *w, gint *h);
void cvr_resize_motion(CvrState *st, gdouble x, gdouble y);
gboolean cvr_resize_idle_cb(gpointer data);
void cvr_resize_flush_pending(CvrState *st);
void cvr_resize_release(CvrState *st, gdouble x, gdouble y);
void cvr_resize_size_changed(CvrState *st);
void cvr_resize_area_resized(CvrState *st, gint width, gint height);
gboolean cvr_resize_settle_timeout(gpointer data);
void cvr_resize_settle_now(CvrState *st);
gboolean cvr_resize_is_active(const CvrState *st);
GdkPixbuf *cvr_resize_intermediate_pixbuf(CvrState *st, gint pw, gint ph);
void cvr_resize_clear_cache(CvrState *st);
void cvr_resize_cancel(CvrState *st);

#endif
