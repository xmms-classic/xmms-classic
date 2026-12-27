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
#include "cvr_resize.h"
#include "cvr_draw.h"
#include "cvr_frame.h"
#include "cvr_scale.h"

#include "xmms/dock_snap.h"
#include "xmms/skin.h"
#include "xmms/window_placement.h"

void cvr_resize_begin(CvrState *st, gint start_w, gint start_h,
		      gdouble x, gdouble y)
{
	if (!st)
		return;
	window_placement_cancel_pending();
	dock_snap_begin_resize(st->window);
	g_clear_handle_id(&st->settle_source_id, g_source_remove);
	st->resizing = TRUE;
	st->resize_start_w = start_w;
	st->resize_start_h = start_h;
	st->resize_start_x = x;
	st->resize_start_y = y;
}

void cvr_resize_target_from(CvrState *st, gdouble x, gdouble y,
			    gint *w, gint *h)
{
	static const ResizeSnapAxis width_axis = {
		CVR_MIN_WIDTH, CVR_MIN_WIDTH, CVR_WIDTH_STEP
	};
	static const ResizeSnapAxis height_axis = {
		CVR_MIN_HEIGHT, CVR_MIN_HEIGHT, CVR_HEIGHT_STEP
	};
	gdouble lscale, raw_w, raw_h;

	if (!st || !w || !h)
		return;
	lscale = cvr_window_lscale(st);
	raw_w = st->resize_start_w + (x - st->resize_start_x) / lscale;
	raw_h = st->resize_start_h + (y - st->resize_start_y) / lscale;
	dock_snap_resize(st->window, cvr_window_skin_scale(st),
			 st->resize_start_w, st->resize_start_h,
			 raw_w, raw_h, &width_axis, &height_axis,
			 skin != NULL, w, h);
}

static void apply_motion_target(CvrState *st, gdouble x, gdouble y)
{
	gint w, h, old_w = st->cfg.window_width;
	gint old_h = st->cfg.window_height;
	gint scale = cvr_window_skin_scale(st);

	cvr_resize_target_from(st, x, y, &w, &h);
	if (w != old_w || h != old_h)
	{
		cvr_window_apply_skin_size(st, w, h);
		dock_snap_shift_neighbors(st->window, old_w * scale,
					  old_h * scale, w * scale,
					  h * scale);
	}
}

void cvr_resize_motion(CvrState *st, gdouble x, gdouble y)
{
	if (!st || !st->resizing)
		return;
	apply_motion_target(st, x, y);
}

void cvr_resize_release(CvrState *st, gdouble x, gdouble y)
{
	if (!st || !st->resizing)
		return;
	apply_motion_target(st, x, y);
	st->resizing = FALSE;
	cvr_window_save_config(st);
	cvr_resize_settle_now(st);
}

gboolean cvr_resize_is_active(const CvrState *st)
{
	return st && (st->resizing || st->settle_source_id != 0);
}

static void current_phys_size(CvrState *st, gint *pw, gint *ph)
{
	gdouble phys_scale = cvr_window_skin_scale(st);

	cvr_cover_physical_size(st, st->cfg.window_width,
				st->cfg.window_height, phys_scale, pw, ph);
}

void cvr_resize_settle_now(CvrState *st)
{
	gint pw = 0, ph = 0;

	if (!st)
		return;
	g_clear_handle_id(&st->settle_source_id, g_source_remove);
	if (st->cover_pixbuf)
	{
		current_phys_size(st, &pw, &ph);
		if (pw > 0 && ph > 0 &&
		    (!st->scaled_cover || st->scaled_w != pw ||
		     st->scaled_h != ph ||
		     st->scaled_ratio != st->cfg.preserve_ratio))
		{
			GdkPixbuf *crisp = gdk_pixbuf_scale_simple(
				st->cover_pixbuf, pw, ph, GDK_INTERP_BILINEAR);

			g_clear_object(&st->scaled_cover);
			st->scaled_cover = crisp;
			if (crisp)
			{
				st->scaled_w = pw;
				st->scaled_h = ph;
				st->scaled_ratio = st->cfg.preserve_ratio;
			}
		}
	}
	cvr_window_redraw(st);
}

gboolean cvr_resize_settle_timeout(gpointer data)
{
	cvr_resize_settle_now(data);
	return G_SOURCE_REMOVE;
}

void cvr_resize_size_changed(CvrState *st)
{
	gint pw = 0, ph = 0;

	if (!st || st->resizing || st->closing)
		return;
	current_phys_size(st, &pw, &ph);
	if (st->scaled_cover && pw > 0 &&
	    st->scaled_w == pw && st->scaled_h == ph &&
	    st->scaled_ratio == st->cfg.preserve_ratio)
		return;
	g_clear_handle_id(&st->settle_source_id, g_source_remove);
	st->settle_source_id = g_timeout_add(CVR_SETTLE_TIMEOUT_MS,
					     cvr_resize_settle_timeout, st);
}

GdkPixbuf *cvr_resize_intermediate_pixbuf(CvrState *st, gint pw, gint ph)
{
	gint orig_w, orig_h, rw = 0, rh = 0, tw, th;
	gdouble scale;
	gboolean reuse = FALSE;

	if (!st || !st->cover_pixbuf || pw <= 0 || ph <= 0)
		return NULL;
	orig_w = gdk_pixbuf_get_width(st->cover_pixbuf);
	orig_h = gdk_pixbuf_get_height(st->cover_pixbuf);
	if (st->prereduced_cover && st->prereduced_origin == st->cover_pixbuf)
	{
		rw = gdk_pixbuf_get_width(st->prereduced_cover);
		rh = gdk_pixbuf_get_height(st->prereduced_cover);
		reuse = pw <= rw && ph <= rh &&
			rw <= CVR_PREREDUCE_FACTOR * pw &&
			rh <= CVR_PREREDUCE_FACTOR * ph;
	}
	if (!reuse)
	{
		GdkPixbuf *src = st->cover_pixbuf;
		GdkPixbuf *small;

		scale = (gdouble) (CVR_PREREDUCE_FACTOR * pw) / orig_w;
		gdouble sy = (gdouble) (CVR_PREREDUCE_FACTOR * ph) / orig_h;

		if (sy < scale)
			scale = sy;
		if (scale > 1.0)
			scale = 1.0;
		tw = MAX(1, (gint) (orig_w * scale));
		th = MAX(1, (gint) (orig_h * scale));
		if (st->prereduced_cover &&
		    st->prereduced_origin == st->cover_pixbuf &&
		    rw >= tw && rh >= th)
			src = st->prereduced_cover;
		small = gdk_pixbuf_scale_simple(src, tw, th,
						GDK_INTERP_TILES);
		if (!small)
			return NULL;
		g_clear_object(&st->prereduced_cover);
		st->prereduced_cover = small;
		st->prereduced_origin = st->cover_pixbuf;
	}
	return st->prereduced_cover;
}

void cvr_resize_area_resized(CvrState *st, gint width, gint height)
{
	gint sw, sh;

	if (!st || st->closing || width <= 0 || height <= 0)
		return;
	cvr_skin_size_from_widget(width, height, cvr_window_lscale(st),
				  &sw, &sh);
	if (sw == st->last_alloc_w && sh == st->last_alloc_h)
		return;
	st->last_alloc_w = sw;
	st->last_alloc_h = sh;
	if (st->resizing)
		return;
	st->cfg.window_width = sw;
	st->cfg.window_height = sh;
	cvr_resize_size_changed(st);
	cvr_window_redraw(st);
}

void cvr_resize_clear_cache(CvrState *st)
{
	if (!st)
		return;
	g_clear_object(&st->prereduced_cover);
	st->prereduced_origin = NULL;
}

void cvr_resize_cancel(CvrState *st)
{
	if (!st)
		return;
	g_clear_handle_id(&st->settle_source_id, g_source_remove);
	st->resizing = FALSE;
}

void cvr_resize_abort(CvrState *st)
{
	gboolean changed;

	if (!st || !st->resizing)
		return;
	changed = st->cfg.window_width != st->resize_start_w ||
		st->cfg.window_height != st->resize_start_h;
	st->resizing = FALSE;
	cvr_resize_settle_now(st);
	if (changed)
		cvr_window_save_config(st);
}
