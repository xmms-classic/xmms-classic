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
#include "cvr_dirty.h"
#include "cvr_scale.h"
#include "cvr_thumb.h"

#include <math.h>

#include "xmms/skin.h"

gboolean cvr_clip_intersects(cairo_t *cr, gint x, gint y, gint w, gint h)
{
	gdouble x1, y1, x2, y2;

	if (!cr || w <= 0 || h <= 0)
		return FALSE;
	cairo_clip_extents(cr, &x1, &y1, &x2, &y2);
	if (x2 - x1 <= 0 || y2 - y1 <= 0)
		return FALSE;
	return MIN((gdouble) x + w, x2) - MAX((gdouble) x, x1) > 1e-6 &&
	       MIN((gdouble) y + h, y2) - MAX((gdouble) y, y1) > 1e-6;
}

gboolean cvr_title_dirty_rect(const CvrLayout *l, gint width, GdkRectangle *out)
{
	if (!l || !out || l->title_h <= 0 ||
	    width <= l->frame_left + l->frame_right)
		return FALSE;
	*out = (GdkRectangle){ l->frame_left, l->frame_top,
			      width - l->frame_left - l->frame_right, l->title_h };
	return TRUE;
}

gint cvr_lyric_line_height(const gchar *font)
{
	static gint cached_h;
	static gchar cached_font[128];
	cairo_surface_t *surface;
	cairo_t *cr;
	PangoLayout *layout;
	PangoFontDescription *desc;
	gint h = 18;

	if (cached_h && g_strcmp0(cached_font, font ? font : "") == 0)
		return cached_h;
	surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1, 1);
	cr = cairo_create(surface);
	layout = pango_cairo_create_layout(cr);
	desc = pango_font_description_from_string(font && *font ? font : "Sans 10");
	pango_layout_set_font_description(layout, desc);
	pango_font_description_free(desc);
	pango_layout_set_text(layout, "Ag", -1);
	pango_layout_get_pixel_size(layout, NULL, &h);
	g_object_unref(layout);
	cairo_destroy(cr);
	cairo_surface_destroy(surface);
	cached_h = h > 0 ? h + 3 : 18;
	g_strlcpy(cached_font, font ? font : "", sizeof cached_font);
	return cached_h;
}

gint cvr_lyric_visible_rows(const CvrLayout *l, gint line_h)
{
	gint lh = line_h > 0 ? line_h : 18;
	gint visible;

	if (!l)
		return 1;
	visible = (l->body_h - 8) / lh;
	return visible < 1 ? 1 : visible;
}

gboolean cvr_lyric_row_rect(const CvrLayout *l, gint line_count,
			    gint lyrics_scroll, gint line_index,
			    gint line_h, GdkRectangle *out)
{
	gint visible, slot;

	if (!l || !out || l->lyrics_w <= 0 || line_h <= 0 ||
	    line_index < 0 || line_index >= line_count)
		return FALSE;
	visible = cvr_lyric_visible_rows(l, line_h);
	slot = line_index - lyrics_scroll;
	if (slot < 0 || slot >= visible)
		return FALSE;
	*out = (GdkRectangle){ l->lyrics_x, l->body_y + 3 + slot * line_h,
			      l->lyrics_w, line_h };
	return TRUE;
}

gboolean cvr_lyric_change_dirty_rect(const CvrState *st, const CvrLayout *l,
				     gint width, gboolean skinned,
				     gint old_active, gint old_scroll,
				     gint line_h, GdkRectangle *out)
{
	guint n = st && st->lrc && st->lrc->lines ? st->lrc->lines->len : 0;
	GdkRectangle a, b;
	gboolean has_a, has_b;

	if (!st || !l || !out || l->lyrics_w <= 0 || line_h <= 0)
		return FALSE;
	if (old_scroll != st->lyrics_scroll)
	{
		GdkRectangle pane = { l->lyrics_x, l->body_y, l->lyrics_w, l->body_h };

		*out = pane;
		if (cvr_thumb_visible(l, skinned))
		{
			GdkRectangle track = { width - 15, l->body_y, CVR_THUMB_W, l->body_h };

			gdk_rectangle_union(&pane, &track, out);
		}
		return TRUE;
	}
	has_a = cvr_lyric_row_rect(l, (gint) n, st->lyrics_scroll, old_active, line_h, &a);
	has_b = cvr_lyric_row_rect(l, (gint) n, st->lyrics_scroll, st->active_line, line_h, &b);
	if (!has_a && !has_b)
		return FALSE;
	if (!has_a)
		*out = b;
	else if (!has_b)
		*out = a;
	else
		gdk_rectangle_union(&a, &b, out);
	return TRUE;
}

gboolean cvr_chrome_clip_intersects(cairo_t *cr, const CvrLayout *l,
				    gint width, gint height, gboolean skinned)
{
	gint top_h, border_h;

	if (!cr || !l)
		return FALSE;
	if (!skinned)
		return TRUE;
	top_h = MAX(20, l->frame_top);
	border_h = MAX(0, height - top_h - 38);
	return cvr_clip_intersects(cr, 0, 0, width, top_h) ||
	       cvr_clip_intersects(cr, 0, height - 38, width, 38) ||
	       cvr_clip_intersects(cr, 0, top_h, l->frame_left, border_h) ||
	       cvr_clip_intersects(cr, width - l->frame_right, top_h,
				   l->frame_right, border_h);
}

void cvr_dirty_rect_to_widget(const GdkRectangle *skin, gdouble lscale,
			      GdkRectangle *out)
{
	gdouble x0, y0, x1, y1;

	if (!skin || !out)
		return;
	if (lscale <= 0)
		lscale = 1.0;
	x0 = floor(skin->x * lscale);
	y0 = floor(skin->y * lscale);
	x1 = ceil((skin->x + skin->width) * lscale);
	y1 = ceil((skin->y + skin->height) * lscale);
	*out = (GdkRectangle){ (gint) x0, (gint) y0,
			      MAX(1, (gint) (x1 - x0)), MAX(1, (gint) (y1 - y0)) };
}

static void queue_skin_rect(CvrState *st, const GdkRectangle *r)
{
	GdkRectangle wr;

	cvr_dirty_rect_to_widget(r, cvr_window_lscale(st), &wr);
	cvr_window_redraw_area(st, wr.x, wr.y, wr.width, wr.height);
}

static void layout_for_area(CvrState *st, CvrLayout *l, gint *skin_w)
{
	GtkAllocation allocation;
	gint skin_h;
	gdouble lscale = cvr_window_lscale(st);

	gtk_widget_get_allocation(st->area, &allocation);
	cvr_skin_size_from_widget(allocation.width, allocation.height, lscale, skin_w, &skin_h);
	cvr_layout_compute(st, *skin_w, skin_h, l);
}

void cvr_queue_title_redraw(CvrState *st)
{
	CvrLayout l;
	GdkRectangle r;
	gint sw;

	if (!st || !st->area)
		return;
	layout_for_area(st, &l, &sw);
	if (cvr_title_dirty_rect(&l, sw, &r))
		queue_skin_rect(st, &r);
}

void cvr_queue_lyric_redraw(CvrState *st, gint old_active, gint old_scroll)
{
	CvrLayout l;
	GdkRectangle r;
	gint sw;
	gboolean skinned;

	if (!st || !st->area)
		return;
	layout_for_area(st, &l, &sw);
	skinned = st->cfg.skinned && skin != NULL;
	if (cvr_lyric_change_dirty_rect(st, &l, sw, skinned, old_active, old_scroll,
					cvr_lyric_line_height(st->cfg.font), &r))
		queue_skin_rect(st, &r);
}
