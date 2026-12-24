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
#include "cvr_paths.h"

#include <string.h>

#include "xmms/skin.h"

#define CVR_BUTTON_W 23
#define CVR_BUTTON_H 18
#define CVR_INDEX_CELL 40
#define CVR_INDEX_H 40
#define CVR_TITLE_H 22

#define CVR_FRAME_TOP 18
#define CVR_FRAME_LEFT 11
#define CVR_FRAME_RIGHT 19
#define CVR_FRAME_BOTTOM 37

static void draw_text(cairo_t *cr, const gchar *font, const gchar *text,
		      gint x, gint y, gint width, const GdkRGBA *color)
{
	PangoLayout *layout;
	PangoFontDescription *desc;

	if (!text || !*text)
		return;
	layout = pango_cairo_create_layout(cr);
	desc = pango_font_description_from_string(font && *font ? font : "Sans 10");
	pango_layout_set_font_description(layout, desc);
	pango_font_description_free(desc);
	pango_layout_set_text(layout, text, -1);
	if (width > 0)
	{
		pango_layout_set_width(layout, width * PANGO_SCALE);
		pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
	}
	gdk_cairo_set_source_rgba(cr, color);
	cairo_move_to(cr, x, y);
	pango_cairo_show_layout(cr, layout);
	g_object_unref(layout);
}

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
	l->title_h = st->cfg.show_title ? CVR_TITLE_H : 0;
	l->buttons_h = st->cfg.show_buttons ? CVR_BUTTON_H + 6 : 0;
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
		l->lyrics_icon.y = l->frame_top + 3;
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
	l->controls = skinned && st->cfg.show_buttons;
	if (l->controls)
	{
		const gint bar_y = height - 31;

		l->transport.x = 11;
		l->transport.y = bar_y;
		l->transport.width = 114;
		l->transport.height = 18;
		l->eject.x = 130;
		l->eject.y = bar_y;
		l->eject.width = 22;
		l->eject.height = 16;
		l->shuffle.x = width - 93;
		l->shuffle.y = bar_y;
		l->shuffle.width = 46;
		l->shuffle.height = 15;
		l->repeat.x = width - 47;
		l->repeat.y = bar_y;
		l->repeat.width = 28;
		l->repeat.height = 15;
	}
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

/* Paint the skinned pledit.bmp frame; crop table mirrors the original. */
static void paint_frame(cairo_t *cr, gint width, gint height)
{
	const gint inner_r = width - CVR_FRAME_RIGHT;
	const gint inner_b = height - CVR_FRAME_BOTTOM;
	gint x, y;

	paint_background(cr, &(GdkRGBA){ 0.0, 0.0, 0.0, 1.0 });
	skin_draw_pixmap(cr, SKIN_PLEDIT, 0, 0, 0, 0, 25, CVR_FRAME_TOP);
	for (x = 25; x + 25 <= inner_r; x += 25)
		skin_draw_pixmap(cr, SKIN_PLEDIT, 127, 0, x, 0, 25,
				 CVR_FRAME_TOP);
	if (x < inner_r)
		skin_draw_pixmap(cr, SKIN_PLEDIT, 127, 0, x, 0, inner_r - x,
				 CVR_FRAME_TOP);
	skin_draw_pixmap(cr, SKIN_PLEDIT, 153, 0, width - 25, 0, 25,
			 CVR_FRAME_TOP);
	for (y = CVR_FRAME_TOP; y + 29 <= inner_b; y += 29)
	{
		skin_draw_pixmap(cr, SKIN_PLEDIT, 0, 42, 0, y,
				 CVR_FRAME_LEFT, 29);
		skin_draw_pixmap(cr, SKIN_PLEDIT, 32, 42, inner_r, y,
				 CVR_FRAME_RIGHT, 29);
	}
	if (y < inner_b)
	{
		skin_draw_pixmap(cr, SKIN_PLEDIT, 0, 42, 0, y,
				 CVR_FRAME_LEFT, inner_b - y);
		skin_draw_pixmap(cr, SKIN_PLEDIT, 32, 42, inner_r, y,
				 CVR_FRAME_RIGHT, inner_b - y);
	}
	skin_draw_pixmap(cr, SKIN_PLEDIT, 0, 73, 0, inner_b, CVR_FRAME_LEFT,
			 CVR_FRAME_BOTTOM);
	for (x = CVR_FRAME_LEFT; x + 25 <= inner_r; x += 25)
		skin_draw_pixmap(cr, SKIN_PLEDIT, 179, 1, x, inner_b, 25,
				 CVR_FRAME_BOTTOM);
	if (x < inner_r)
		skin_draw_pixmap(cr, SKIN_PLEDIT, 179, 1, x, inner_b,
				 inner_r - x, CVR_FRAME_BOTTOM);
	skin_draw_pixmap(cr, SKIN_PLEDIT, 257, 72, inner_r, height - 38,
			 CVR_FRAME_RIGHT, 38);
}

/* Skinned bottom control bar; crops mirror the original plugin. */
static void paint_controls(CvrState *st, cairo_t *cr, gint width, gint height,
			   const CvrLayout *l)
{
	if (!l->controls)
		return;
	skin_draw_pixmap(cr, SKIN_CBUTTONS, 0, 0, 11, height - 31, 114, 18);
	if (l->index_h)
		return;
	skin_draw_pixmap(cr, SKIN_MAIN, 164, 88, width - 93, height - 30,
			 74, 19);
	skin_draw_pixmap(cr, SKIN_CBUTTONS, 114, 0, 130, height - 31, 22, 16);
	skin_draw_pixmap(cr, SKIN_SHUFREP, 28, st->shuffle ? 30 : 0,
			 width - 93, height - 31, 46, 15);
	skin_draw_pixmap(cr, SKIN_SHUFREP, 0, st->repeat ? 30 : 0,
			 width - 47, height - 31, 28, 15);
}

static void paint_cover(CvrState *st, cairo_t *cr, const CvrLayout *l,
			const GdkRGBA *panel, const GdkRGBA *fg)
{
	gint x = l->cover_x, y = l->cover_y, w = l->cover_w, h = l->cover_h;
	gint sw, sh, dw, dh, dx, dy;

	gdk_cairo_set_source_rgba(cr, panel);
	cairo_rectangle(cr, x, y, w, h);
	cairo_fill(cr);
	if (!st->cover_pixbuf)
	{
		draw_text(cr, st->cfg.font, "No cover", x + 12, y + h / 2,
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
	if (!st->scaled_cover || st->scaled_w != dw || st->scaled_h != dh ||
	    st->scaled_ratio != st->cfg.preserve_ratio ||
	    (st->scaled_cover && gdk_pixbuf_get_width(st->scaled_cover) != dw))
	{
		g_clear_object(&st->scaled_cover);
		st->scaled_cover = gdk_pixbuf_scale_simple(
			st->cover_pixbuf, dw, dh, GDK_INTERP_BILINEAR);
		st->scaled_w = dw;
		st->scaled_h = dh;
		st->scaled_ratio = st->cfg.preserve_ratio;
	}
	if (st->scaled_cover)
	{
		cairo_save(cr);
		cairo_rectangle(cr, x, y, w, h);
		cairo_clip(cr);
		gdk_cairo_set_source_pixbuf(cr, st->scaled_cover, dx, dy);
		cairo_rectangle(cr, dx, dy, dw, dh);
		cairo_fill(cr);
		cairo_restore(cr);
	}
}

static void paint_lyrics(CvrState *st, cairo_t *cr, const CvrLayout *l,
			 const GdkRGBA *panel, const GdkRGBA *fg,
			 const GdkRGBA *hi)
{
	gint visible, i, line_h = 18;
	guint n = st->lrc && st->lrc->lines ? st->lrc->lines->len : 0;
	PangoLayout *probe;
	PangoFontDescription *desc;

	gdk_cairo_set_source_rgba(cr, panel);
	cairo_rectangle(cr, l->lyrics_x, l->body_y, l->lyrics_w, l->body_h);
	cairo_fill(cr);
	if (!l->lyrics_w)
		return;
	probe = pango_cairo_create_layout(cr);
	desc = pango_font_description_from_string(st->cfg.font && *st->cfg.font ?
						  st->cfg.font : "Sans 10");
	pango_layout_set_font_description(probe, desc);
	pango_font_description_free(desc);
	pango_layout_set_text(probe, "Ag", -1);
	pango_layout_get_pixel_size(probe, NULL, &line_h);
	g_object_unref(probe);
	line_h += 3;
	visible = (l->body_h - 8) / (line_h > 0 ? line_h : 18);
	if (visible < 1)
		visible = 1;
	if (!n)
	{
		draw_text(cr, st->cfg.font, "No lyrics", l->lyrics_x + 6,
			  l->body_y + 6, l->lyrics_w - 12, fg);
		return;
	}
	if (st->lyrics_scroll < 0)
		st->lyrics_scroll = 0;
	if (st->lyrics_scroll > (gint) n - 1)
		st->lyrics_scroll = n > 0 ? (gint) n - 1 : 0;
	for (i = 0; i < visible; i++)
	{
		gint index = st->lyrics_scroll + i;
		CvrLrcLine *line;
		gint y = l->body_y + 4 + i * line_h;
		const GdkRGBA *color;

		if (index >= (gint) n)
			break;
		line = g_ptr_array_index(st->lrc->lines, index);
		color = index == st->active_line ? hi : fg;
		if (index == st->active_line)
		{
			gdk_cairo_set_source_rgba(cr, panel);
			cairo_rectangle(cr, l->lyrics_x + 2, y - 1,
					l->lyrics_w - 4, line_h);
			cairo_fill(cr);
		}
		draw_text(cr, st->cfg.font, line->text, l->lyrics_x + 6, y,
			  l->lyrics_w - 12, (GdkRGBA *) color);
	}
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
		draw_text(cr, st->cfg.font, glyphs[i],
			  l->buttons[i].x + 4,
			  l->buttons[i].y + 1, 0, fg);
	}
}

static void paint_index(CvrState *st, cairo_t *cr, const CvrLayout *l,
			const GdkRGBA *panel, const GdkRGBA *fg)
{
	guint i;

	if (!l->index_h)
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
		GdkPixbuf *pix = cvr_pixbuf_from_file(path);

		gdk_cairo_set_source_rgba(cr, fg);
		cairo_rectangle(cr, r->x, r->y, r->width, r->height);
		cairo_set_line_width(cr, index == st->cover_index ? 2.0 : 0.8);
		cairo_stroke(cr);
		if (pix)
		{
			GdkPixbuf *small = gdk_pixbuf_scale_simple(
				pix, r->width - 4, r->height - 4,
				GDK_INTERP_BILINEAR);
			if (small)
			{
				gdk_cairo_set_source_pixbuf(cr, small,
							    r->x + 2, r->y + 2);
				cairo_rectangle(cr, r->x + 2, r->y + 2,
						r->width - 4, r->height - 4);
				cairo_fill(cr);
				g_object_unref(small);
			}
			g_object_unref(pix);
		}
	}
}

void cvr_draw_paint(CvrState *st, cairo_t *cr, gint width, gint height)
{
	CvrLayout l;
	GdkRGBA bg, panel, fg, hi;
	gboolean skinned;
	gchar *title;

	cvr_layout_compute(st, width, height, &l);
	cvr_draw_theme(st, &skinned, &bg, &panel, &fg, &hi);
	if (skinned)
	{
		paint_frame(cr, width, height);
		paint_controls(st, cr, width, height, &l);
	}
	else
		paint_background(cr, &bg);
	title = cvr_window_title_text(st);
	if (l.title_h)
	{
		gdk_cairo_set_source_rgba(cr, &panel);
		cairo_rectangle(cr, l.frame_left, l.frame_top,
				width - l.frame_left - l.frame_right,
				l.title_h);
		cairo_fill(cr);
		draw_text(cr, st->cfg.font, title, l.frame_left + 6,
			  l.frame_top + 2,
			  width - l.frame_left - l.frame_right - 30, &fg);
		if (st->cfg.lyrics_enabled)
		{
			GdkPixbuf *icon = NULL;
			gchar *path = cvr_asset_path(st->lyrics_visible ?
						    "lyrics_yes.png" :
						    "lyrics_no.png");
			icon = cvr_pixbuf_from_file(path);
			g_free(path);
			if (icon)
			{
				GdkPixbuf *small = gdk_pixbuf_scale_simple(
					icon, 16, 16, GDK_INTERP_BILINEAR);
				if (small)
				{
					gdk_cairo_set_source_pixbuf(
						cr, small, l.lyrics_icon.x,
						l.lyrics_icon.y);
					cairo_rectangle(cr, l.lyrics_icon.x,
							l.lyrics_icon.y, 16, 16);
					cairo_fill(cr);
					g_object_unref(small);
				}
				g_object_unref(icon);
			}
		}
	}
	g_free(title);
	paint_cover(st, cr, &l, &panel, &fg);
	if (l.lyrics_w)
		paint_lyrics(st, cr, &l, &panel, &fg, &hi);
	paint_index(st, cr, &l, &panel, &fg);
	paint_buttons(st, cr, &l, skinned, &panel, &fg);
}

CvrHit cvr_draw_hit(CvrState *st, gdouble x, gdouble y, gint width,
		    gint height)
{
	CvrLayout l;
	CvrHit hit = { CVR_HIT_NONE, 0 };
	gint i;

	cvr_layout_compute(st, width, height, &l);
	if (l.controls)
	{
		static const gint src_x[5] = { 0, 23, 46, 69, 92 };
		gint j;

		if (x >= l.transport.x &&
		    x < l.transport.x + l.transport.width &&
		    y >= l.transport.y &&
		    y < l.transport.y + l.transport.height)
		{
			for (j = 4; j >= 0; j--)
			{
				if (x >= l.transport.x + src_x[j])
				{
					hit.kind = (CvrHitKind)
						   (CVR_HIT_PREV + j);
					return hit;
				}
			}
		}
		if (!l.index_h)
		{
			if (x >= l.eject.x && x < l.eject.x + l.eject.width &&
			    y >= l.eject.y && y < l.eject.y + l.eject.height)
			{
				hit.kind = CVR_HIT_EJECT;
				return hit;
			}
			if (x >= l.shuffle.x &&
			    x < l.shuffle.x + l.shuffle.width &&
			    y >= l.shuffle.y &&
			    y < l.shuffle.y + l.shuffle.height)
			{
				hit.kind = CVR_HIT_SHUFFLE;
				return hit;
			}
			if (x >= l.repeat.x &&
			    x < l.repeat.x + l.repeat.width &&
			    y >= l.repeat.y && y < l.repeat.y + l.repeat.height)
			{
				hit.kind = CVR_HIT_REPEAT;
				return hit;
			}
		}
		return hit;
	}
	if (l.title_h && l.lyrics_icon.width > 0 &&
	    x >= l.lyrics_icon.x && x < l.lyrics_icon.x + l.lyrics_icon.width &&
	    y >= l.lyrics_icon.y && y < l.lyrics_icon.y + l.lyrics_icon.height)
	{
		hit.kind = CVR_HIT_LYRICS;
		return hit;
	}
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
