#include "vis-trace-check.h"
#include <glib.h>
#include "xmms.h"
#include "visualization.h"
#include "vis_frame.h"

Config cfg;
Vis *active_vis;
SVis *mainwin_svis;
extern struct VisPluginData *vp_data;

gboolean get_input_playing(void)
{
	return TRUE;
}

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

static gint freq_calls;
static gint16 seen_freq[2][VIS_FRAME_FREQ_BINS];

static void capture_freq(gint16 data[2][VIS_FRAME_FREQ_BINS])
{
	memcpy(seen_freq, data, sizeof (seen_freq));
	freq_calls++;
}

static void test_classic_and_legacy_share_frequency(void)
{
	VisPlugin plugin = {
		.num_freq_chs_wanted = 1,
		.render_freq = capture_freq,
	};
	gint16 source[2][VIS_FRAME_PCM_SAMPLES];
	gint16 pcm[2][VIS_FRAME_PCM_SAMPLES];
	gint16 freq[2][VIS_FRAME_FREQ_BINS];
	GList *node;
	guint before;
	gint i;

	init_cfg();
	cfg.vis_type = VIS_OFF;
	cfg.player_shaded = FALSE;
	node = g_list_append(NULL, &plugin);
	vp_data = g_new0(struct VisPluginData, 1);
	vp_data->enabled_list = node;
	for (i = 0; i < VIS_FRAME_PCM_SAMPLES; i++)
	{
		source[0][i] = (i & 1) ? 12000 : -12000;
		source[1][i] = source[0][i];
	}
	vis_frame_clear();
	vis_frame_push(100, source, 2, VIS_FRAME_PCM_SAMPLES);
	g_assert_true(vis_frame_select(100));
	before = vis_trace_count(path, "\"stage\":\"vis.transform\"");
	vis_send_data(source, 2, VIS_FRAME_PCM_SAMPLES);
	g_assert_cmpint(freq_calls, ==, 1);
	g_assert_cmpuint(vis_trace_count(path,
					"\"stage\":\"vis.transform\"") - before,
			 ==, 1);
	g_assert_true(vis_frame_select_compute(100, FALSE, 0, TRUE, 1,
					       pcm, freq));
	g_assert_cmpuint(vis_trace_count(path,
					"\"stage\":\"vis.transform\"") - before,
			 ==, 1);
	g_assert_cmpmem(seen_freq, sizeof (seen_freq), freq, sizeof (freq));
	g_list_free(node);
	g_free(vp_data);
	vp_data = NULL;
	vis_frame_clear();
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
	g_test_add_func("/vis/classic-legacy-share-frequency",
			test_classic_and_legacy_share_frequency);
	int result = g_test_run();
	g_unlink(path);
	g_free(path);
	g_rmdir(dir);
	return result;
}
