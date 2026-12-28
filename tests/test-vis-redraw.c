#include "vis-trace-check.h"
#include <glib.h>
#include "xmms.h"

Config cfg;

/* Production vis_draw()/svis_draw() look this up through the skin. */
void get_skin_viscolor(guchar vis_color[24][3])
{
	memset(vis_color, 0, 24 * 3);
}

static gchar *path;

static void init_cfg(void)
{
	memset(&cfg, 0, sizeof (cfg));
	cfg.vis_type = VIS_ANALYZER;
	cfg.analyzer_type = ANALYZER_BARS;
	cfg.analyzer_mode = ANALYZER_NORMAL;
	cfg.analyzer_peaks = TRUE;
	cfg.analyzer_falloff = FALLOFF_FAST;
	cfg.peaks_falloff = FALLOFF_SLOW;
	cfg.vis_refresh = REFRESH_FULL;
}

static void test_vis_marks_redraw(void)
{
	GList *wlist = NULL;
	cairo_surface_t *parent;
	Vis *vis;
	guchar data[75];
	gboolean redraw;

	memset(data, 3, sizeof (data));
	init_cfg();
	parent = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 76, 16);
	vis = create_vis(&wlist, parent, 0, 0, 76);

	g_assert_true(vis->vs_widget.draw == vis_draw);

	vis->vs_widget.redraw = FALSE;
	vis_timeout_func(vis, data);
	g_assert_true(vis->vs_widget.redraw);
	redraw = FALSE;
	draw_widget_list(wlist, &redraw, FALSE);
	g_assert_true(redraw);
	vis_trace_check(path, "vis.draw", "detail");

	g_usleep(20000);
	vis->vs_widget.redraw = FALSE;
	vis_timeout_func(vis, data);
	g_assert_true(vis->vs_widget.redraw);

	g_list_free(wlist);
	cairo_surface_destroy(parent);
}

static void test_svis_marks_redraw(void)
{
	GList *wlist = NULL;
	cairo_surface_t *parent;
	SVis *svis;
	guchar data[75];
	gboolean redraw;

	memset(data, 2, sizeof (data));
	init_cfg();
	parent = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 38, 5);
	svis = create_svis(&wlist, parent, 0, 0);

	g_assert_true(svis->vs_widget.draw == svis_draw);

	svis->vs_widget.redraw = FALSE;
	svis_timeout_func(svis, data);
	g_assert_true(svis->vs_widget.redraw);
	redraw = FALSE;
	draw_widget_list(wlist, &redraw, FALSE);
	g_assert_true(redraw);
	vis_trace_check(path, "vis.draw", "detail");

	g_list_free(wlist);
	cairo_surface_destroy(parent);
}

static guint dirty_notifications;

static void count_dirty(void *widget)
{
	(void) widget;
	dirty_notifications++;
}

static void test_widget_dirty_notifies_owner(void)
{
	GList *wlist = NULL;
	Widget *widget = g_new0(Widget, 1);

	add_widget(&wlist, widget);
	dirty_notifications = 0;
	widget_set_dirty_notify(count_dirty);
	widget->redraw = FALSE;
	draw_widget(widget);
	g_assert_true(widget->redraw);
	g_assert_cmpuint(dirty_notifications, ==, 1);
	clear_widget_list_redraw(wlist);
	g_assert_false(widget->redraw);
	widget_set_dirty_notify(NULL);
	g_list_free(wlist);
	pthread_mutex_destroy(&widget->mutex);
	g_free(widget);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_autofree gchar *dir = g_dir_make_tmp("vis-trace-XXXXXX", NULL);
	g_assert_nonnull(dir);
	path = vis_trace_setup(dir, TRUE);
	g_test_add_func("/vis/main-analyzer-marks-redraw",
			test_vis_marks_redraw);
	g_test_add_func("/vis/shaded-analyzer-marks-redraw",
			test_svis_marks_redraw);
	g_test_add_func("/vis/widget-dirty-notifies-owner",
			test_widget_dirty_notifies_owner);
	int result = g_test_run();
	g_unlink(path);
	g_free(path);
	g_rmdir(dir);
	return result;
}
