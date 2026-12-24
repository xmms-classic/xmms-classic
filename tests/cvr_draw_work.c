#include "cvr_draw_work.h"

#include <string.h>
#include <cairo.h>
#include <gdk/gdk.h>
#include <gdk-pixbuf/gdk-pixbuf.h>

#include "General/coverviewerxp/cvr_controls.h"

static CvrDrawWork work;
static GHashTable *live_surfaces;

extern GdkPixbuf *__real_gdk_pixbuf_new_from_file(const gchar *filename, GError **error);
extern GdkPixbuf *__real_gdk_pixbuf_scale_simple(GdkPixbuf *pixbuf, gint width, gint height, GdkInterpType interp_type);
extern void __real_gdk_cairo_set_source_pixbuf(cairo_t *cr, const GdkPixbuf *pixbuf, gdouble pixbuf_x, gdouble pixbuf_y);
extern void __real_cvr_controls_paint(CvrState *st, cairo_t *cr, gint width, gint height, const CvrLayout *l);
extern cairo_surface_t *__real_cairo_image_surface_create(cairo_format_t format, int width, int height);
extern void __real_cairo_surface_destroy(cairo_surface_t *surface);

void cvr_draw_work_reset(void)
{
	memset(&work, 0, sizeof(work));
}

CvrDrawWork cvr_draw_work_get(void)
{
	return work;
}

guint cvr_draw_live_surfaces(void)
{
	return live_surfaces ? g_hash_table_size(live_surfaces) : 0;
}

GdkPixbuf *__wrap_gdk_pixbuf_new_from_file(const gchar *filename, GError **error)
{
	work.image_loads++;
	return __real_gdk_pixbuf_new_from_file(filename, error);
}

GdkPixbuf *__wrap_gdk_pixbuf_scale_simple(GdkPixbuf *pixbuf, gint width, gint height, GdkInterpType interp_type)
{
	work.scale_ops++;
	if (pixbuf)
	{
		work.last_scale_src_w = gdk_pixbuf_get_width(pixbuf);
		work.last_scale_src_h = gdk_pixbuf_get_height(pixbuf);
	}
	work.last_scale_dst_w = width;
	work.last_scale_dst_h = height;
	work.last_scale_interp = interp_type;
	return __real_gdk_pixbuf_scale_simple(pixbuf, width, height, interp_type);
}

void __wrap_gdk_cairo_set_source_pixbuf(cairo_t *cr, const GdkPixbuf *pixbuf, gdouble pixbuf_x, gdouble pixbuf_y)
{
	work.blit_ops++;
	__real_gdk_cairo_set_source_pixbuf(cr, pixbuf, pixbuf_x, pixbuf_y);
}

void __wrap_cvr_controls_paint(CvrState *st, cairo_t *cr, gint width, gint height, const CvrLayout *l)
{
	work.chrome_paints++;
	__real_cvr_controls_paint(st, cr, width, height, l);
}

cairo_surface_t *__wrap_cairo_image_surface_create(cairo_format_t format, int width, int height)
{
	cairo_surface_t *surface = __real_cairo_image_surface_create(format, width, height);

	if (!live_surfaces)
		live_surfaces = g_hash_table_new(g_direct_hash, g_direct_equal);
	g_hash_table_add(live_surfaces, surface);
	work.surface_creates++;
	return surface;
}

void __wrap_cairo_surface_destroy(cairo_surface_t *surface)
{
	if (live_surfaces && surface)
		g_hash_table_remove(live_surfaces, surface);
	__real_cairo_surface_destroy(surface);
}
