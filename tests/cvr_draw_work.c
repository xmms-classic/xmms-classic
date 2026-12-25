#include "cvr_draw_work.h"

#include <string.h>
#include <cairo.h>
#include <gdk/gdk.h>
#include <gdk-pixbuf/gdk-pixbuf.h>

#include <gtk/gtk.h>

#include "General/coverviewerxp/cvr_cache.h"
#include "General/coverviewerxp/cvr_controls.h"
#include "General/coverviewerxp/cvr_ui.h"

static CvrDrawWork work;
static GHashTable *live_surfaces;
static GPtrArray *text_calls;
static gint override_w, override_h;
static GdkPixbuf *orig_source;

extern GdkPixbuf *__real_gdk_pixbuf_new_from_file(const gchar *filename, GError **error);
extern GdkPixbuf *__real_gdk_pixbuf_scale_simple(GdkPixbuf *pixbuf, gint width, gint height, GdkInterpType interp_type);
extern void __real_gdk_cairo_set_source_pixbuf(cairo_t *cr, const GdkPixbuf *pixbuf, gdouble pixbuf_x, gdouble pixbuf_y);
extern void __real_cvr_controls_paint(CvrState *st, cairo_t *cr, gint width, gint height, const CvrLayout *l);
extern cairo_surface_t *__real_cairo_image_surface_create(cairo_format_t format, int width, int height);
extern void __real_cairo_surface_destroy(cairo_surface_t *surface);
extern GdkPixbuf *__real_cvr_cache_thumb(CvrState *st, const gchar *path, gint width, gint height);
extern void __real_cvr_title_draw_text(cairo_t *cr, const gchar *font, const gchar *text, gint x, gint y, gint width, const GdkRGBA *color);

static void text_rec_free(gpointer data)
{
	CvrDrawText *rec = data;

	g_free(rec->text);
	g_free(rec);
}

void cvr_draw_work_reset(void)
{
	memset(&work, 0, sizeof(work));
	if (!text_calls)
		text_calls = g_ptr_array_new_with_free_func(text_rec_free);
	g_ptr_array_set_size(text_calls, 0);
}

void cvr_draw_work_set_widget_size(gint w, gint h)
{
	override_w = w > 0 ? w : 0;
	override_h = h > 0 ? h : 0;
}

void cvr_draw_work_set_orig_source(GdkPixbuf *pixbuf)
{
	orig_source = pixbuf;
}

CvrDrawWork cvr_draw_work_get(void)
{
	return work;
}

guint cvr_draw_live_surfaces(void)
{
	return live_surfaces ? g_hash_table_size(live_surfaces) : 0;
}

const CvrDrawText *cvr_draw_work_text(guint i)
{
	g_assert_nonnull(text_calls);
	g_assert_cmpuint(i, <, text_calls->len);
	return g_ptr_array_index(text_calls, i);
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
		work.max_scale_src_w = MAX(work.max_scale_src_w, work.last_scale_src_w);
		if (pixbuf == orig_source)
			work.orig_scale_ops++;
	}
	work.last_scale_dst_w = width;
	work.last_scale_dst_h = height;
	work.last_scale_interp = interp_type;
	return __real_gdk_pixbuf_scale_simple(pixbuf, width, height, interp_type);
}

void __wrap_gdk_cairo_set_source_pixbuf(cairo_t *cr, const GdkPixbuf *pixbuf, gdouble pixbuf_x, gdouble pixbuf_y)
{
	work.blit_ops++;
	if (pixbuf)
		work.last_blit_w = gdk_pixbuf_get_width(pixbuf);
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

void __wrap_gtk_widget_queue_draw(GtkWidget *widget)
{
	(void) widget;
	work.full_draws++;
}

void __wrap_gtk_widget_get_allocation(GtkWidget *widget, GtkAllocation *allocation)
{
	(void) widget;
	*allocation = (GtkAllocation){ 0, 0, override_w > 0 ? override_w : 300, override_h > 0 ? override_h : 300 };
}

gint __wrap_gtk_widget_get_width(GtkWidget *widget)
{
	(void) widget;
	return override_w > 0 ? override_w : 300;
}

gint __wrap_gtk_widget_get_height(GtkWidget *widget)
{
	(void) widget;
	return override_h > 0 ? override_h : 300;
}

GdkPixbuf *__wrap_cvr_cache_thumb(CvrState *st, const gchar *path, gint width, gint height)
{
	work.index_thumb_paints++;
	return __real_cvr_cache_thumb(st, path, width, height);
}

void __wrap_cvr_title_draw_text(cairo_t *cr, const gchar *font, const gchar *text, gint x, gint y, gint width, const GdkRGBA *color)
{
	CvrDrawText *rec = g_new0(CvrDrawText, 1);

	rec->x = x;
	rec->y = y;
	rec->width = width;
	rec->text = g_strdup(text);
	work.text_draws++;
	if (!text_calls)
		text_calls = g_ptr_array_new_with_free_func(text_rec_free);
	g_ptr_array_add(text_calls, rec);
	__real_cvr_title_draw_text(cr, font, text, x, y, width, color);
}

void __wrap_gtk_widget_set_size_request(GtkWidget *widget, gint w, gint h)
{
	(void) widget;
	(void) w;
	(void) h;
}

gboolean __wrap_gtk_widget_get_mapped(GtkWidget *widget)
{
	(void) widget;
	return FALSE;
}

static GtkWidget *visible_widget;
static gboolean visible_value;
static guint visible_hides, visible_shows;

GtkWidget *cvr_test_visible_widget(void)
{
	return visible_widget;
}

gboolean cvr_test_visible_value(void)
{
	return visible_value;
}

guint cvr_test_visible_hides(void)
{
	return visible_hides;
}

guint cvr_test_visible_shows(void)
{
	return visible_shows;
}

void cvr_test_visible_reset(void)
{
	visible_widget = NULL;
	visible_value = TRUE;
	visible_hides = 0;
	visible_shows = 0;
}

void __wrap_gtk_widget_set_visible(GtkWidget *widget, gboolean visible)
{
	visible_widget = widget;
	visible_value = visible;
	if (visible)
		visible_shows++;
	else
		visible_hides++;
}
