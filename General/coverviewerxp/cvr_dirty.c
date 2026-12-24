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
#include "cvr_resize.h"
#include "cvr_scale.h"
#include "cvr_thumb.h"
#include "cvr_title.h"

#include <math.h>

#include "libxmms/xmmsctrl.h"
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
	cairo_surface_t *surface;
	cairo_t *cr;
	PangoLayout *layout;
	PangoFontDescription *desc;
	gint h = 18;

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
	return h > 0 ? h + 3 : 18;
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
	*out = (GdkRectangle){ l->lyrics_x + 2, l->body_y + 3 + slot * line_h,
			      l->lyrics_w - 4, line_h };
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

gboolean cvr_window_tick(gpointer data)
{
	CvrState *st = data;
	gboolean redraw = FALSE, title_dirty = FALSE, lyric_dirty = FALSE;
	gint active = -1, old_active = -1, old_scroll = 0;
	gboolean playing = FALSE;
	gint64 position = 0;

	if (st->closing)
	{
		st->tick_tag = 0;
		return G_SOURCE_REMOVE;
	}
	if (st->window)
	{
		gint skin_id = skin ? skin_get_id() : 0;
		gint sscale = cvr_window_skin_scale(st);

		if (skin_id != st->last_skin_id || sscale != st->last_skin_scale)
		{
			st->last_skin_id = skin_id;
			cvr_window_apply_default_size(st);
			redraw = TRUE;
		}
	}
	if (st->area)
	{
		GtkAllocation allocation;
		gint sw, sh;

		gtk_widget_get_allocation(st->area, &allocation);
		cvr_skin_size_from_widget(allocation.width, allocation.height,
					  cvr_window_lscale(st), &sw, &sh);
		if (sw != st->last_alloc_w || sh != st->last_alloc_h)
		{
			st->last_alloc_w = sw;
			st->last_alloc_h = sh;
			st->cfg.window_width = sw;
			st->cfg.window_height = sh;
			cvr_resize_size_changed(st);
			redraw = TRUE;
		}
		if (sw > 0 && cvr_title_advance(st, sw))
			title_dirty = TRUE;
	}
	if (st->session >= 0)
	{
		gint length = xmms_remote_get_playlist_length(st->session);

		if (length > 0)
		{
			gint pos = xmms_remote_get_playlist_pos(st->session);
			gchar *file = xmms_remote_get_playlist_file(st->session, pos);
			gchar *title = xmms_remote_get_playlist_title(st->session, pos);

			if (g_strcmp0(file, st->current_file) != 0)
			{
				cvr_window_update_track(st, file, title);
				redraw = TRUE;
			}
			g_free(file);
			g_free(title);
		}
		else if (st->current_file)
		{
			cvr_window_update_track(st, NULL, NULL);
			redraw = TRUE;
		}
		playing = xmms_remote_is_playing(st->session);
		position = xmms_remote_get_output_time(st->session);
		if (playing != st->playing)
		{
			st->playing = playing;
			redraw = TRUE;
		}
		if (st->cfg.skinned && skin && st->cfg.show_buttons)
		{
			gboolean shuffled = xmms_remote_is_shuffle(st->session);
			gboolean repeated = xmms_remote_is_repeat(st->session);

			if (shuffled != st->shuffle)
			{
				st->shuffle = shuffled;
				redraw = TRUE;
			}
			if (repeated != st->repeat)
			{
				st->repeat = repeated;
				redraw = TRUE;
			}
		}
		st->position_ms = position;
		active = cvr_lrc_active_line(st->lrc, position);
		if (active != st->active_line)
		{
			lyric_dirty = TRUE;
			old_active = st->active_line;
			old_scroll = st->lyrics_scroll;
			st->active_line = active;
			if (st->lyrics_visible && active >= 0 &&
			    active < st->lyrics_scroll)
				st->lyrics_scroll = active;
		}
	}
	{
		guint count = st->covers ? st->covers->paths->len : 0;

		if (st->cfg.slideshow && count > 1)
		{
			st->slide_elapsed_ms += 250;
			if (st->slide_elapsed_ms >= st->cfg.slideshow_interval_ms)
			{
				st->slide_elapsed_ms = 0;
				cvr_window_next_cover(st, 1);
				redraw = TRUE;
			}
		}
	}
	if (redraw)
		cvr_window_redraw(st);
	else
	{
		if (title_dirty)
			cvr_queue_title_redraw(st);
		if (lyric_dirty)
			cvr_queue_lyric_redraw(st, old_active, old_scroll);
	}
	return G_SOURCE_CONTINUE;
}
