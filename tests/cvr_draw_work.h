#ifndef CVR_DRAW_WORK_H
#define CVR_DRAW_WORK_H

#include <glib.h>
#include <gtk/gtk.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gdk/gdk.h>

typedef struct
{
	gint x, y, width;
	gchar *text;
} CvrDrawText;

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
	guint full_draws;
	guint index_thumb_paints;
	guint text_draws;
	guint orig_scale_ops;
	gint max_scale_src_w;
	gint last_blit_w;
} CvrDrawWork;

void cvr_draw_work_reset(void);
CvrDrawWork cvr_draw_work_get(void);
guint cvr_draw_live_surfaces(void);
const CvrDrawText *cvr_draw_work_text(guint i);
void cvr_draw_work_set_widget_size(gint w, gint h);
void cvr_draw_work_set_orig_source(GdkPixbuf *pixbuf);

/* Recording seam for gtk_widget_set_visible wraps. */
GtkWidget *cvr_test_visible_widget(void);
gboolean cvr_test_visible_value(void);
guint cvr_test_visible_hides(void);
guint cvr_test_visible_shows(void);
void cvr_test_visible_reset(void);

/* Recording seam for the widget key handler registration. */
gboolean cvr_test_send_key(guint keyval);
void cvr_test_key_reset(void);

void cvr_test_remote_set_track(const gchar *file, gint length, gint pos);
void cvr_test_remote_set_time(gint position_ms, gboolean playing);
void cvr_test_remote_set_shuffle_repeat(gboolean shuffle, gboolean repeat);

#endif
