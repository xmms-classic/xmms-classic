#include "cvr_draw_work.h"

#include <gdk/gdk.h>
#include <gdk-pixbuf/gdk-pixbuf.h>

static CvrDrawWork work;

extern GdkPixbuf *__real_gdk_pixbuf_new_from_file(const gchar *filename, GError **error);
extern GdkPixbuf *__real_gdk_pixbuf_scale_simple(GdkPixbuf *pixbuf, gint width, gint height, GdkInterpType interp_type);
extern void __real_gdk_cairo_set_source_pixbuf(cairo_t *cr, const GdkPixbuf *pixbuf, gdouble pixbuf_x, gdouble pixbuf_y);

void cvr_draw_work_reset(void)
{
	work.image_loads = 0;
	work.scale_ops = 0;
	work.blit_ops = 0;
}

CvrDrawWork cvr_draw_work_get(void)
{
	return work;
}

GdkPixbuf *__wrap_gdk_pixbuf_new_from_file(const gchar *filename, GError **error)
{
	work.image_loads++;
	return __real_gdk_pixbuf_new_from_file(filename, error);
}

GdkPixbuf *__wrap_gdk_pixbuf_scale_simple(GdkPixbuf *pixbuf, gint width, gint height, GdkInterpType interp_type)
{
	work.scale_ops++;
	return __real_gdk_pixbuf_scale_simple(pixbuf, width, height, interp_type);
}

void __wrap_gdk_cairo_set_source_pixbuf(cairo_t *cr, const GdkPixbuf *pixbuf, gdouble pixbuf_x, gdouble pixbuf_y)
{
	work.blit_ops++;
	__real_gdk_cairo_set_source_pixbuf(cr, pixbuf, pixbuf_x, pixbuf_y);
}
