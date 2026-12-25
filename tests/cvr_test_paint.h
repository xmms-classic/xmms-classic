#ifndef CVR_TEST_PAINT_H
#define CVR_TEST_PAINT_H

#include <cairo.h>

#include "General/coverviewerxp/cvr_scale.h"

/* Test-only unscaled paint: the production backing pipeline at 1x. */
static void cvr_test_paint_unscaled(CvrState *st, cairo_t *cr, gint w, gint h)
{
	cvr_paint_backing(st, cr, w, h, 1.0, 1.0);
}

#endif
