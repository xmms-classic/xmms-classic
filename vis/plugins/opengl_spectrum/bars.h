#ifndef VIS_BARS_H
#define VIS_BARS_H

#include <glib.h>

#define BARS_NUM_BANDS 16
#define BARS_FLOATS_PER_VERTEX 6
#define BARS_VERTEX_COUNT (BARS_NUM_BANDS * BARS_NUM_BANDS * 36)
#define BARS_DATA_FLOATS (BARS_VERTEX_COUNT * BARS_FLOATS_PER_VERTEX)

void bars_build(const gfloat heights[BARS_NUM_BANDS][BARS_NUM_BANDS],
		gfloat *out);
void bars_mvp(gfloat *out, gfloat x_angle, gfloat y_angle,
	      gfloat z_angle);

#endif
