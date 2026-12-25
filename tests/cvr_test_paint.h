/*
 * CoverViewerXP plugin for XMMS Classic
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#ifndef CVR_TEST_PAINT_H
#define CVR_TEST_PAINT_H

#include <cairo.h>

#include "General/coverviewerxp/cvr_scale.h"

/* Test-only unscaled paint: the production backing pipeline at 1x.
 * Production always paints through cvr_draw_paint_scaled. */
static void cvr_test_paint_unscaled(CvrState *st, cairo_t *cr, gint w, gint h)
{
	cvr_paint_backing(st, cr, w, h, 1.0, 1.0);
}

#endif
