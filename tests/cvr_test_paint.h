#ifndef CVR_TEST_PAINT_H
#define CVR_TEST_PAINT_H

#include <cairo.h>

#include "General/coverviewerxp/cvr_scale.h"

static void cvr_test_paint_unscaled(CvrState *st, cairo_t *cr, gint w, gint h)
{
	cvr_draw_paint_scaled(st, cr, w, h, 1.0, 1.0);
}

#endif
