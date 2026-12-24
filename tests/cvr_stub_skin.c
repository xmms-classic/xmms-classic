/* Headless skin seam for the test-coverviewerxp draw tests.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "cvr_stub_skin.h"

#include "General/coverviewerxp/cvr_ui.h"

static Skin stub_skin;
static GdkRGBA stub_colors[6];
static guint stub_color_counts[6];
static GArray *stub_draws;
static guint stub_skin_id = 42;

Skin *skin = NULL;

void cvr_stub_skin_set(gboolean present)
{
	skin = present ? &stub_skin : NULL;
}

void cvr_stub_skin_clear_draws(void)
{
	if (!stub_draws)
		stub_draws = g_array_new(FALSE, TRUE, sizeof(CvrStubDraw));
	g_array_set_size(stub_draws, 0);
	memset(stub_color_counts, 0, sizeof stub_color_counts);
}

void cvr_stub_skin_reset(void)
{
	cvr_stub_skin_clear_draws();
	stub_skin_id++;
}

guint cvr_stub_draw_count(void)
{
	return stub_draws ? stub_draws->len : 0;
}

const CvrStubDraw *cvr_stub_draw(guint i)
{
	g_assert_nonnull(stub_draws);
	g_assert_cmpuint(i, <, stub_draws->len);
	return &g_array_index(stub_draws, CvrStubDraw, i);
}

guint cvr_stub_color_queries(SkinColorIndex si)
{
	return stub_color_counts[si];
}

GdkRGBA *get_skin_color(SkinColorIndex si)
{
	stub_color_counts[si]++;
	/* Distinct per index and non-black even for index 0. */
	stub_colors[si] = (GdkRGBA){ (si + 1) / 6.0, (si + 2) / 12.0,
				     (si + 3) / 18.0, 1.0 };
	return &stub_colors[si];
}

int skin_get_id(void)
{
	return stub_skin_id;
}

void skin_draw_pixmap(cairo_t *cr, SkinIndex si, gint xsrc, gint ysrc,
		      gint xdest, gint ydest, gint width, gint height)
{
	CvrStubDraw rec = { si, xsrc, ysrc, xdest, ydest, width, height };

	if (si == SKIN_PLEDIT && skin && skin->pledit.def_pixmap)
	{
		cairo_save(cr);
		cairo_rectangle(cr, xdest, ydest, width, height);
		cairo_clip(cr);
		cairo_set_source_surface(cr, skin->pledit.def_pixmap,
					 xdest - xsrc, ydest - ysrc);
		cairo_paint(cr);
		cairo_restore(cr);
	}
	if (!stub_draws)
		stub_draws = g_array_new(FALSE, TRUE, sizeof(CvrStubDraw));
	g_array_append_val(stub_draws, rec);
}

/* Stand-in for the window module symbol referenced by cvr_draw.c. */
static gchar *stub_title;

void cvr_stub_set_title(const gchar *title)
{
	g_free(stub_title);
	stub_title = g_strdup(title);
}

gchar *__wrap_cvr_window_title_text(const CvrState *st)
{
	(void) st;
	return g_strdup(stub_title ? stub_title : "Stub Title");
}
