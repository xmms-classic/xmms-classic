#ifndef COVERVIEWERXP_CVR_THUMB_H
#define COVERVIEWERXP_CVR_THUMB_H

#include "cvr_draw.h"

#define CVR_THUMB_W 8
#define CVR_THUMB_H 18

gboolean cvr_thumb_visible(const CvrState *st, const CvrLayout *l,
			   gboolean skinned);
gint cvr_thumb_y(const CvrState *st, const CvrLayout *l, gint visible);
void cvr_thumb_paint(CvrState *st, cairo_t *cr, const CvrLayout *l,
		     gint width, gint visible, gboolean skinned);

#endif
