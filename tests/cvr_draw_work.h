#ifndef CVR_DRAW_WORK_H
#define CVR_DRAW_WORK_H

#include <glib.h>
#include <gdk-pixbuf/gdk-pixbuf.h>

typedef struct
{
	guint image_loads;
	guint scale_ops;
	guint blit_ops;
	gint last_scale_src_w;
	gint last_scale_src_h;
	gint last_scale_dst_w;
	gint last_scale_dst_h;
	gint last_scale_interp;
	guint chrome_paints;
	guint surface_creates;
} CvrDrawWork;

void cvr_draw_work_reset(void);
CvrDrawWork cvr_draw_work_get(void);
guint cvr_draw_live_surfaces(void);

#endif
