#ifndef CVR_DRAW_WORK_H
#define CVR_DRAW_WORK_H

#include <glib.h>

typedef struct
{
	guint image_loads;
	guint scale_ops;
	guint blit_ops;
} CvrDrawWork;

void cvr_draw_work_reset(void);
CvrDrawWork cvr_draw_work_get(void);

#endif
