/*
 * CoverViewerXP plugin for XMMS Classic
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
#include "cvr_draw.h"
#include "cvr_cache.h"
#include "cvr_controls.h"
#include "cvr_dirty.h"
#include "cvr_frame.h"
#include "cvr_resize.h"
#include "cvr_thumb.h"
#include "cvr_title.h"

#include <string.h>

#include "xmms/skin.h"

#define CVR_BUTTON_W 23
#define CVR_BUTTON_H 18
#define CVR_INDEX_CELL 40
#define CVR_INDEX_H 40

void cvr_draw_theme(CvrState *st, gboolean *skinned, GdkRGBA *bg,
		    GdkRGBA *panel, GdkRGBA *fg, GdkRGBA *hi)
{
	*skinned = st->cfg.skinned && skin != NULL;
	if (*skinned)
	{
		GdkRGBA *normal = get_skin_color(SKIN_PLEDIT_NORMAL);
		GdkRGBA *current = get_skin_color(SKIN_PLEDIT_CURRENT);

		*panel = (GdkRGBA){ 0.0, 0.0, 0.0, 1.0 };
		*fg = normal ? *normal : (GdkRGBA){ 0.85, 0.85, 0.85, 1.0 };
		*hi = current ? *current : (GdkRGBA){ 1.0, 0.92, 1.0, 1.0 };
		*bg = *panel;
		fg->alpha = 1.0;
		hi->alpha = 1.0;
	}
	else
	{
		*panel = (GdkRGBA){ 0.05, 0.08, 0.12, 0.82 };
		*fg = (GdkRGBA){ 0.92, 0.92, 0.92, 1.0 };
		*hi = (GdkRGBA){ 1.0, 0.85, 0.25, 1.0 };
		*bg = (GdkRGBA){ 0.10, 0.10, 0.11, 1.0 };
	}
}

void cvr_layout_compute(CvrState *st, gint width, gint height,
			CvrLayout *l)
{
	gint i;
	guint count = st->covers ? st->covers->paths->len : 0;
	gboolean skinned = st->cfg.skinned && skin != NULL;

	memset(l, 0, sizeof(*l));
	l->frame_top = skinned ? CVR_FRAME_TOP : 0;
	l->frame_left = skinned ? CVR_FRAME_LEFT : 0;
	l->frame_right = skinned ? CVR_FRAME_RIGHT : 0;
	l->frame_bottom = skinned ? CVR_FRAME_BOTTOM : 0;
	l->title_h = st->cfg.show_title ?
		     (skinned ? cvr_title_band_height(st->cfg.font) :
				CVR_TITLE_H) : 0;
	l->buttons_h = st->cfg.show_buttons && !skinned ?
			CVR_BUTTON_H + 6 : 0;
	l->index_h = st->cfg.show_index && count > 1 ? CVR_INDEX_H : 0;
	l->body_y = l->frame_top + l->title_h;
	l->body_h = height - l->frame_top - l->frame_bottom -
		    l->title_h - l->buttons_h - l->index_h;
	if (l->body_h < 40)
		l->body_h = height > 40 ? height - 40 : height;
	l->buttons_y = l->body_y + l->body_h;
	l->index_y = l->buttons_y + l->buttons_h;
	l->lyrics_w = 0;
	if (st->cfg.lyrics_enabled && st->lyrics_visible)
	{
		gint inner_w = width - l->frame_left - l->frame_right;

		l->lyrics_w = inner_w * 45 / 100;
		if (l->lyrics_w < 140)
			l->lyrics_w = inner_w / 2;
		if (l->lyrics_w > inner_w - 120)
			l->lyrics_w = inner_w / 2;
	}
	l->cover_x = l->frame_left;
	l->cover_y = l->body_y;
	l->cover_w = width - l->frame_left - l->frame_right - l->lyrics_w;
	l->cover_h = l->body_h;
	l->lyrics_x = l->cover_x + l->cover_w;
	if (st->cfg.show_title && st->cfg.lyrics_enabled)
	{
		l->lyrics_icon.x = width - l->frame_right - 20;
		l->lyrics_icon.y = skinned ?
			l->frame_top + (l->title_h - 16) / 2 :
			l->frame_top + 3;
		l->lyrics_icon.width = 16;
		l->lyrics_icon.height = 16;
	}
	for (i = 0; i < 5; i++)
	{
		l->buttons[i].x = l->frame_left + 6 + i * CVR_BUTTON_W;
		l->buttons[i].y = l->buttons_y + 3;
		l->buttons[i].width = i == 4 ? 22 : CVR_BUTTON_W;
		l->buttons[i].height = CVR_BUTTON_H;
	}
	cvr_controls_compute(skinned, st->cfg.show_buttons, width, height,
			      l);
	if (l->index_h)
	{
		guint max = (guint) ((width - l->frame_left -
				      l->frame_right) / CVR_INDEX_CELL);
		guint start = 0;

		if (max > G_N_ELEMENTS(l->index_rects))
			max = G_N_ELEMENTS(l->index_rects);
		if (count > max && st->cover_index >= max)
			start = st->cover_index - max + 1;
		l->index_start = start;
		l->index_count = count - start;
		if (l->index_count > max)
			l->index_count = max;
		for (i = 0; i < (gint) l->index_count; i++)
		{
			l->index_rects[i].x = l->frame_left + 4 +
					      i * CVR_INDEX_CELL;
			l->index_rects[i].y = l->index_y + 4;
			l->index_rects[i].width = 34;
			l->index_rects[i].height = 32;
		}
	}
}

static void paint_background(cairo_t *cr, const GdkRGBA *bg)
{
	gdk_cairo_set_source_rgba(cr, bg);
	cairo_paint(cr);
}

static void paint_pixbuf_rect(cairo_t *cr, GdkPixbuf *pix, gdouble x, gdouble y,
			      gdouble w, gdouble h)
{
	gint pw = gdk_pixbuf_get_width(pix);
	gint ph = gdk_pixbuf_get_height(pix);
	cairo_matrix_t matrix;

	gdk_cairo_set_source_pixbuf(cr, pix, 0, 0);
	cairo_matrix_init(&matrix, pw / w, 0, 0, ph / h, -x * pw / w, -y * ph / h);
	cairo_pattern_set_matrix(cairo_get_source(cr), &matrix);
	cairo_rectangle(cr, x, y, w, h);
	cairo_fill(cr);
}

void cvr_cover_physical_size(CvrState *st, gint width, gint height,
			     gdouble phys_scale, gint *pw, gint *ph)
{
	CvrLayout l;
	gint sw, sh, dw, dh;

	*pw = 0;
	*ph = 0;
	if (!st || !st->cover_pixbuf)
		return;
	cvr_layout_compute(st, width, height, &l);
	sw = gdk_pixbuf_get_width(st->cover_pixbuf);
	sh = gdk_pixbuf_get_height(st->cover_pixbuf);
	if (st->cfg.preserve_ratio)
	{
		gdouble sx = (gdouble) (l.cover_w - 8) / sw;
		gdouble sy = (gdouble) (l.cover_h - 8) / sh;
		gdouble scale = sx < sy ? sx : sy;

		dw = MAX(1, (gint) (sw * scale));
		dh = MAX(1, (gint) (sh * scale));
	}
	else
	{
		dw = l.cover_w;
		dh = l.cover_h;
	}
	*pw = MAX(1, (gint) (dw * phys_scale + 0.5));
	*ph = MAX(1, (gint) (dh * phys_scale + 0.5));
}

static void paint_cover(CvrState *st, cairo_t *cr, const CvrLayout *l,
			const GdkRGBA *panel, const GdkRGBA *fg,
			gdouble phys_scale)
{
	gint x = l->cover_x, y = l->cover_y, w = l->cover_w, h = l->cover_h;
	gint sw, sh, dw, dh, dx, dy;
	GdkPixbuf *src = st->scaled_cover;

	if (!cvr_clip_intersects(cr, x, y, w, h))
		return;
	gdk_cairo_set_source_rgba(cr, panel);
	cairo_rectangle(cr, x, y, w, h);
	cairo_fill(cr);
	if (!st->cover_pixbuf)
	{
		cvr_title_draw_text(cr, st->cfg.font, "No cover", x + 12, y + h / 2,
			  w - 24, fg);
		return;
	}
	sw = gdk_pixbuf_get_width(st->cover_pixbuf);
	sh = gdk_pixbuf_get_height(st->cover_pixbuf);
	if (st->cfg.preserve_ratio)
	{
		gdouble sx = (gdouble) (w - 8) / sw;
		gdouble sy = (gdouble) (h - 8) / sh;
		gdouble scale = sx < sy ? sx : sy;

		dw = MAX(1, (gint) (sw * scale));
		dh = MAX(1, (gint) (sh * scale));
		dx = x + (w - dw) / 2;
		dy = y + (h - dh) / 2;
	}
	else
	{
		dw = w;
		dh = h;
		dx = x;
		dy = y;
	}
	gint pw = MAX(1, (gint) (dw * phys_scale + 0.5));
	gint ph = MAX(1, (gint) (dh * phys_scale + 0.5));

	if (cvr_resize_is_active(st) &&
	    (!src || st->scaled_w != pw || st->scaled_h != ph ||
	     st->scaled_ratio != st->cfg.preserve_ratio))
		src = cvr_resize_intermediate_pixbuf(st, pw, ph);
	else if (!src || st->scaled_w != pw || st->scaled_h != ph ||
	    st->scaled_ratio != st->cfg.preserve_ratio)
	{
		g_clear_object(&st->scaled_cover);
		st->scaled_cover = gdk_pixbuf_scale_simple(
			st->cover_pixbuf, pw, ph, GDK_INTERP_BILINEAR);
		st->scaled_w = pw;
		st->scaled_h = ph;
		st->scaled_ratio = st->cfg.preserve_ratio;
		src = st->scaled_cover;
	}
	if (src)
	{
		cairo_save(cr);
		cairo_rectangle(cr, x, y, w, h);
		cairo_clip(cr);
		paint_pixbuf_rect(cr, src, dx, dy, dw, dh);
		cairo_restore(cr);
	}
}

static gint paint_lyrics(CvrState *st, cairo_t *cr, const CvrLayout *l,
			 const GdkRGBA *panel, const GdkRGBA *fg,
			 const GdkRGBA *hi)
{
	gint visible, i, line_h;
	guint n = st->lrc && st->lrc->lines ? st->lrc->lines->len : 0;

	if (!l->lyrics_w)
		return 0;
	line_h = cvr_lyric_line_height(st->cfg.font);
	visible = cvr_lyric_visible_rows(l, line_h);
	if (st->lyrics_scroll < 0)
		st->lyrics_scroll = 0;
	if (st->lyrics_scroll > (gint) n - 1)
		st->lyrics_scroll = n > 0 ? (gint) n - 1 : 0;
	if (!cvr_clip_intersects(cr, l->lyrics_x, l->body_y, l->lyrics_w, l->body_h))
		return visible;
	gdk_cairo_set_source_rgba(cr, panel);
	cairo_rectangle(cr, l->lyrics_x, l->body_y, l->lyrics_w, l->body_h);
	cairo_fill(cr);
	if (!n)
	{
		cvr_title_draw_text(cr, st->cfg.font, "No lyrics", l->lyrics_x + 6,
			  l->body_y + 6, l->lyrics_w - 12, fg);
		return visible;
	}
	for (i = 0; i < visible; i++)
	{
		gint index = st->lyrics_scroll + i;
		CvrLrcLine *line;
		GdkRectangle row;
		gint y = l->body_y + 4 + i * line_h;
		const GdkRGBA *color;

		if (index >= (gint) n)
			break;
		cvr_lyric_row_rect(l, (gint) n, st->lyrics_scroll, index, line_h, &row);
		if (!cvr_clip_intersects(cr, row.x, row.y, row.width, row.height))
			continue;
		line = g_ptr_array_index(st->lrc->lines, index);
		color = index == st->active_line ? hi : fg;
		if (index == st->active_line)
		{
			gdk_cairo_set_source_rgba(cr, panel);
			cairo_rectangle(cr, l->lyrics_x + 2, y - 1,
					l->lyrics_w - 4, line_h);
			cairo_fill(cr);
		}
		cvr_title_draw_text(cr, st->cfg.font, line->text, l->lyrics_x + 6, y,
			  l->lyrics_w - 12, (GdkRGBA *) color);
	}
	return visible;
}

static void paint_buttons(CvrState *st, cairo_t *cr, const CvrLayout *l,
			  gboolean skinned, const GdkRGBA *panel,
			  const GdkRGBA *fg)
{
	static const gchar *glyphs[5] = { "|<", ">", "||", "[]", ">|" };
	gint i;

	if (!l->buttons_h || (skinned && skin))
		return;
	for (i = 0; i < 5; i++)
	{
		gdk_cairo_set_source_rgba(cr, panel);
		cairo_rectangle(cr, l->buttons[i].x, l->buttons[i].y,
				l->buttons[i].width, l->buttons[i].height);
		cairo_fill(cr);
		cvr_title_draw_text(cr, st->cfg.font, glyphs[i],
				  l->buttons[i].x + 4,
				  l->buttons[i].y + 1, 0, fg);
	}
}

static void paint_index(CvrState *st, cairo_t *cr, const CvrLayout *l,
			const GdkRGBA *panel, const GdkRGBA *fg,
			gdouble phys_scale)
{
	guint i;

	if (!l->index_h || !cvr_clip_intersects(cr, l->cover_x, l->index_y,
					    l->cover_w + l->lyrics_w, l->index_h))
		return;
	gdk_cairo_set_source_rgba(cr, panel);
	cairo_rectangle(cr, l->cover_x, l->index_y,
			l->cover_w + l->lyrics_w, l->index_h);
	cairo_fill(cr);
	for (i = 0; i < l->index_count; i++)
	{
		const GdkRectangle *r = &l->index_rects[i];
		guint index = l->index_start + i;
		gchar *path = g_ptr_array_index(st->covers->paths, index);
		gint tw = MAX(1, (gint) ((r->width - 4) * phys_scale));
		gint th = MAX(1, (gint) ((r->height - 4) * phys_scale));
		GdkPixbuf *small;

		if (!cvr_clip_intersects(cr, r->x, r->y, r->width, r->height))
			continue;
		small = cvr_cache_thumb(st, path, tw, th);
		gdk_cairo_set_source_rgba(cr, fg);
		cairo_rectangle(cr, r->x, r->y, r->width, r->height);
		cairo_set_line_width(cr, index == st->cover_index ? 2.0 : 0.8);
		cairo_stroke(cr);
		if (small)
			paint_pixbuf_rect(cr, small, r->x + 2, r->y + 2, r->width - 4, r->height - 4);
	}
}

void cvr_draw_paint_chrome(CvrState *st, cairo_t *cr, gint width, gint height)
{
	CvrLayout l;
	GdkRGBA bg, panel, fg, hi;
	gboolean skinned;

	cvr_layout_compute(st, width, height, &l);
	cvr_draw_theme(st, &skinned, &bg, &panel, &fg, &hi);
	if (!cvr_chrome_clip_intersects(cr, &l, width, height, skinned))
		return;
	if (!skinned)
	{
		paint_background(cr, &bg);
		return;
	}
	cvr_cache_chrome_paint(st, cr, width, height, &l, &bg);
}

void cvr_draw_paint_interior(CvrState *st, cairo_t *cr, gint width,
			     gint height, gdouble phys_scale)
{
	CvrLayout l;
	GdkRGBA bg, panel, fg, hi;
	gboolean skinned;
	gchar *title;
	gint lyrics_lines = 0;

	cvr_layout_compute(st, width, height, &l);
	cvr_draw_theme(st, &skinned, &bg, &panel, &fg, &hi);
	title = cvr_window_title_text(st);
	if (l.title_h && cvr_clip_intersects(cr, l.frame_left, l.frame_top,
					     width - l.frame_left - l.frame_right, l.title_h))
	{
		if (skinned)
			cvr_title_paint(st, cr, &l, width, title, &fg);
		else
		{
			gdk_cairo_set_source_rgba(cr, &panel);
			cairo_rectangle(cr, l.frame_left, l.frame_top,
					width - l.frame_left - l.frame_right,
					l.title_h);
			cairo_fill(cr);
			cvr_title_draw_text(cr, st->cfg.font, title, l.frame_left + 6,
				  l.frame_top + 2,
				  width - l.frame_left - l.frame_right - 30,
				  &fg);
		}
		if (st->cfg.lyrics_enabled && cvr_clip_intersects(cr, l.lyrics_icon.x,
								  l.lyrics_icon.y, 16, 16))
		{
			GdkPixbuf *icon = cvr_cache_lyrics_icon(st, st->lyrics_visible, phys_scale);

			if (icon)
				paint_pixbuf_rect(cr, icon, l.lyrics_icon.x, l.lyrics_icon.y, 16, 16);
		}
	}
	g_free(title);
	paint_cover(st, cr, &l, &panel, &fg, phys_scale);
	lyrics_lines = paint_lyrics(st, cr, &l, &panel, &fg, &hi);
	cvr_thumb_paint(st, cr, &l, width, lyrics_lines, skinned);
	paint_index(st, cr, &l, &panel, &fg, phys_scale);
	paint_buttons(st, cr, &l, skinned, &panel, &fg);
}

void cvr_draw_paint(CvrState *st, cairo_t *cr, gint width, gint height)
{
	cvr_draw_paint_chrome(st, cr, width, height);
	cvr_draw_paint_interior(st, cr, width, height, 1.0);
}

CvrHit cvr_draw_hit(CvrState *st, gdouble x, gdouble y, gint width,
		    gint height)
{
	CvrLayout l;
	CvrHit hit = { CVR_HIT_NONE, 0 };
	gint i;

	cvr_layout_compute(st, width, height, &l);
	{
		CvrHit frame = cvr_frame_hit((gint) x, (gint) y, width, height,
					     st->cfg.skinned && skin != NULL);

		if (frame.kind == CVR_HIT_MAXIMIZE && st->frame_size.maximized)
			frame.kind = CVR_HIT_RESTORE;
		if (frame.kind != CVR_HIT_NONE)
			return frame;
	}
	if (cvr_controls_hit(&l, x, y, &hit))
		return hit;
	if (l.title_h && l.lyrics_icon.width > 0 &&
	    x >= l.lyrics_icon.x && x < l.lyrics_icon.x + l.lyrics_icon.width &&
	    y >= l.lyrics_icon.y && y < l.lyrics_icon.y + l.lyrics_icon.height)
	{
		hit.kind = CVR_HIT_LYRICS;
		return hit;
	}
	if (!l.controls)
	{
		for (i = 0; i < 5; i++)
		{
			if (x >= l.buttons[i].x &&
			    x < l.buttons[i].x + l.buttons[i].width &&
			    y >= l.buttons[i].y &&
			    y < l.buttons[i].y + l.buttons[i].height)
			{
				hit.kind = (CvrHitKind) (CVR_HIT_PREV + i);
				return hit;
			}
		}
	}
	for (i = 0; i < (gint) l.index_count; i++)
	{
		if (x >= l.index_rects[i].x &&
		    x < l.index_rects[i].x + l.index_rects[i].width &&
		    y >= l.index_rects[i].y &&
		    y < l.index_rects[i].y + l.index_rects[i].height)
		{
			hit.kind = CVR_HIT_INDEX;
			hit.index = l.index_start + (guint) i;
			return hit;
		}
	}
	return hit;
}
