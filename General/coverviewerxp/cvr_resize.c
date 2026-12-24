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

#include "xmms/skin.h"

void cvr_resize_begin(CvrState *st, gint start_w, gint start_h,
		      gdouble x, gdouble y)
{
	if (!st)
		return;
	g_clear_handle_id(&st->settle_source_id, g_source_remove);
	st->resizing = TRUE;
	st->resize_start_w = start_w;
	st->resize_start_h = start_h;
	st->resize_start_x = x;
	st->resize_start_y = y;
	st->resize_pending_x = x;
	st->resize_pending_y = y;
	st->resize_pending_valid = FALSE;
}

void cvr_resize_target_from(CvrState *st, gdouble x, gdouble y,
			    gint *w, gint *h)
{
	gdouble lscale;

	if (!st || !w || !h)
		return;
	lscale = cvr_window_lscale(st);
	cvr_frame_resize_from(st->resize_start_w, st->resize_start_h,
			      (x - st->resize_start_x) / lscale,
			      (y - st->resize_start_y) / lscale,
			      st->cfg.skinned && skin != NULL, w, h);
}

static void apply_motion_target(CvrState *st, gdouble x, gdouble y)
{
	gint w, h;

	cvr_resize_target_from(st, x, y, &w, &h);
	if (w != st->cfg.window_width || h != st->cfg.window_height)
		cvr_window_apply_skin_size(st, w, h);
}

void cvr_resize_motion(CvrState *st, gdouble x, gdouble y)
{
	if (!st || !st->resizing)
		return;
	st->resize_pending_x = x;
	st->resize_pending_y = y;
	st->resize_pending_valid = TRUE;
	if (!st->resize_source_id)
		st->resize_source_id = g_idle_add(cvr_resize_idle_cb, st);
}

void cvr_resize_flush_pending(CvrState *st)
{
	if (!st)
		return;
	g_clear_handle_id(&st->resize_source_id, g_source_remove);
	if (!st->resizing || !st->resize_pending_valid)
		return;
	st->resize_pending_valid = FALSE;
	apply_motion_target(st, st->resize_pending_x, st->resize_pending_y);
}

gboolean cvr_resize_idle_cb(gpointer data)
{
	cvr_resize_flush_pending(data);
	return G_SOURCE_REMOVE;
}

void cvr_resize_release(CvrState *st, gdouble x, gdouble y)
{
	if (!st || !st->resizing)
		return;
	g_clear_handle_id(&st->resize_source_id, g_source_remove);
	st->resizing = FALSE;
	st->resize_pending_valid = FALSE;
	st->resize_pending_x = x;
	st->resize_pending_y = y;
	apply_motion_target(st, x, y);
	cvr_window_save_config(st);
	cvr_resize_settle_now(st);
}

gboolean cvr_resize_is_active(const CvrState *st)
{
	return st && (st->resizing || st->settle_source_id != 0);
}

static void current_phys_size(CvrState *st, gint *pw, gint *ph)
{
	gdouble phys_scale = (st->cfg.skinned && skin) ?
		cvr_window_skin_scale(st) : 1.0;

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

void cvr_window_check_size(CvrState *st)
{
	gint w, h, sw, sh;

	if (!st || !st->area || st->closing)
		return;
	w = gtk_widget_get_width(st->area);
	h = gtk_widget_get_height(st->area);
	if (w <= 0 || h <= 0)
		return;
	cvr_skin_size_from_widget(w, h, cvr_window_lscale(st), &sw, &sh);
	if (sw == st->last_alloc_w && sh == st->last_alloc_h)
		return;
	st->last_alloc_w = sw;
	st->last_alloc_h = sh;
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
	g_clear_handle_id(&st->resize_source_id, g_source_remove);
	g_clear_handle_id(&st->settle_source_id, g_source_remove);
	st->resize_pending_valid = FALSE;
	st->resizing = FALSE;
}
