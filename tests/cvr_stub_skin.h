/* Headless skin seam for the test-coverviewerxp draw tests.
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef CVR_STUB_SKIN_H
#define CVR_STUB_SKIN_H

#include <glib.h>

#include "xmms/skin.h"

typedef struct
{
	SkinIndex si;
	gint xsrc;
	gint ysrc;
	gint xdest;
	gint ydest;
	gint width;
	gint height;
} CvrStubDraw;

void cvr_stub_skin_set(gboolean present);
void cvr_stub_set_title(const gchar *title);
void cvr_stub_skin_reset(void);
void cvr_stub_skin_clear_draws(void);
guint cvr_stub_draw_count(void);
const CvrStubDraw *cvr_stub_draw(guint i);
guint cvr_stub_color_queries(SkinColorIndex si);

#endif
