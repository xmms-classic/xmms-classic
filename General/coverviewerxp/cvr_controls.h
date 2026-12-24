#ifndef CVR_CONTROLS_H
#define CVR_CONTROLS_H

#include "cvr_draw.h"

void cvr_controls_compute(gboolean skinned, gint width, gint height,
			  CvrLayout *l);
void cvr_controls_paint(CvrState *st, cairo_t *cr, gint width, gint height,
			const CvrLayout *l);
gboolean cvr_controls_hit(const CvrLayout *l, gdouble x, gdouble y,
			  CvrHit *hit);

#endif
