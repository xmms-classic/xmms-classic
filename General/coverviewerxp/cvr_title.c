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
#include "cvr_title.h"
#include "cvr_draw.h"

#include "xmms/skin.h"

#define CVR_TITLE_SCROLL_STEP 3
#define CVR_TITLE_SEP " *** "



/* Shared offscreen context for headless text measurement. */
static cairo_t *title_measure_cr(void)
{
	static cairo_surface_t *surface;

	if (!surface)
		surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32,
						     1, 1);
	return cairo_create(surface);
}

static PangoLayout *title_layout(cairo_t *cr, const gchar *font,
				 const gchar *text)
{
	PangoLayout *layout;
	PangoFontDescription *desc;

	layout = pango_cairo_create_layout(cr);
	desc = pango_font_description_from_string(font && *font ? font :
						  "Sans 10");
	pango_layout_set_font_description(layout, desc);
	pango_font_description_free(desc);
	pango_layout_set_text(layout, text, -1);
	return layout;
}

void cvr_title_draw_text(cairo_t *cr, const gchar *font, const gchar *text,
			 gint x, gint y, gint width, const GdkRGBA *color)
{
	PangoLayout *layout;

	if (!text || !*text)
		return;
	layout = title_layout(cr, font, text);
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

gint cvr_title_band_height(const gchar *font)
{
	static gint cached_h;
	static gchar cached_font[64];
	cairo_t *cr;
	PangoLayout *layout;
	gint h = CVR_TITLE_H;

	if (cached_h && g_strcmp0(cached_font, font ? font : "") == 0)
		return cached_h;
	cr = title_measure_cr();
	layout = title_layout(cr, font, "Ag");
	pango_layout_get_pixel_size(layout, NULL, &h);
	g_object_unref(layout);
	cairo_destroy(cr);
	h += 6;
	if (h < CVR_TITLE_H)
		h = CVR_TITLE_H;
	g_strlcpy(cached_font, font ? font : "", sizeof cached_font);
	cached_h = h;
	return h;
}

gint cvr_title_cycle_width(const gchar *font, const gchar *title)
{
	cairo_t *cr;
	PangoLayout *layout;
	gchar *cycle_text;
	gint w = 0;

	if (!title || !*title)
		return 0;
	cycle_text = g_strconcat(title, CVR_TITLE_SEP, NULL);
	cr = title_measure_cr();
	layout = title_layout(cr, font, cycle_text);
	pango_layout_get_pixel_size(layout, &w, NULL);
	g_object_unref(layout);
	cairo_destroy(cr);
	g_free(cycle_text);
	return w;
}

void cvr_title_reset(CvrState *st)
{
	st->title_scroll = 0;
}

gboolean cvr_title_advance(CvrState *st, gint width)
{
	gboolean skinned = st->cfg.skinned && skin != NULL;
	cairo_t *cr;
	PangoLayout *layout;
	gint text_w = 0, avail;
	gchar *title;

	if (!skinned || !st->cfg.show_title)
	{
		if (st->title_scroll)
		{
			st->title_scroll = 0;
			return TRUE;
		}
		return FALSE;
	}
	title = cvr_window_title_text(st);
	avail = width - CVR_FRAME_LEFT - CVR_FRAME_RIGHT - 8;
	if (st->cfg.lyrics_enabled)
		avail -= 20;
	cr = title_measure_cr();
	layout = title_layout(cr, st->cfg.font, title);
	pango_layout_get_pixel_size(layout, &text_w, NULL);
	g_object_unref(layout);
	cairo_destroy(cr);
	if (text_w <= avail)
	{
		if (st->title_scroll)
		{
			st->title_scroll = 0;
		}
		else
		{
			g_free(title);
			return FALSE;
		}
	}
	else
	{
		gint cycle_w = cvr_title_cycle_width(st->cfg.font, title);

		st->title_scroll += CVR_TITLE_SCROLL_STEP;
		if (st->title_scroll >= cycle_w)
			st->title_scroll -= cycle_w;
	}
	g_free(title);
	return TRUE;
}

/* Skinned title band: black background, scrolling text, underline. */
void cvr_title_paint(CvrState *st, cairo_t *cr, const CvrLayout *l,
				gint width, const gchar *title,
				const GdkRGBA *fg)
{
	const gint band_w = width - l->frame_left - l->frame_right;
	const gint text_x = l->frame_left + 2;
	const gint text_y = l->frame_top + 3;
	cairo_t *mcr;
	PangoLayout *layout;
	gchar *double_text;
	gint text_w = 0, cycle_w, avail = band_w - 8;
	gint off, clip_w = band_w;

	gdk_cairo_set_source_rgba(cr, &(GdkRGBA){ 0.0, 0.0, 0.0, 1.0 });
	cairo_rectangle(cr, l->frame_left, l->frame_top, band_w, l->title_h);
	cairo_fill(cr);
	gdk_cairo_set_source_rgba(cr, fg);
	if (st->cfg.lyrics_enabled)
	{
		avail -= 20;
		clip_w -= 20;
	}
	if (title && *title)
	{
		mcr = title_measure_cr();
		layout = title_layout(mcr, st->cfg.font, title);
		pango_layout_get_pixel_size(layout, &text_w, NULL);
		g_object_unref(layout);
		cairo_destroy(mcr);
	}
	cairo_save(cr);
	cairo_rectangle(cr, l->frame_left, l->frame_top, clip_w,
			l->title_h);
	cairo_clip(cr);
	if (title && *title && text_w > avail)
	{
		cycle_w = cvr_title_cycle_width(st->cfg.font, title);
		double_text = g_strconcat(title, CVR_TITLE_SEP, title,
					  CVR_TITLE_SEP, NULL);
		mcr = title_measure_cr();
		layout = title_layout(mcr, st->cfg.font, double_text);
		cairo_destroy(mcr);
		g_free(double_text);
		for (off = -st->title_scroll; off < band_w; off += cycle_w)
		{
			cairo_move_to(cr, text_x + off, text_y);
			pango_cairo_show_layout(cr, layout);
		}
		g_object_unref(layout);
	}
	else if (title && *title)
	{
		mcr = title_measure_cr();
		layout = title_layout(mcr, st->cfg.font, title);
		cairo_destroy(mcr);
		cairo_move_to(cr, text_x, text_y);
		pango_cairo_show_layout(cr, layout);
		g_object_unref(layout);
	}
	cairo_restore(cr);
	gdk_cairo_set_source_rgba(cr, fg);
	cairo_rectangle(cr, l->frame_left, l->frame_top + l->title_h - 1,
			band_w, 1);
	cairo_fill(cr);
}
