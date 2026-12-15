#ifndef VIS_DIRECT_GL_H
#define VIS_DIRECT_GL_H

#include <glib.h>

#include "bars.h"

void direct_gl_render(const gfloat heights[BARS_NUM_BANDS][BARS_NUM_BANDS],
		      gfloat x_angle, gfloat y_angle, gfloat z_angle,
		      gboolean valid);
void direct_gl_cleanup(void);

#endif
