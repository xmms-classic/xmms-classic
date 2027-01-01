#include <glib.h>
#include <string.h>
#include "xmms.h"
#include "main_internal.h"
#include "mainwin_refresh.h"

Config cfg;
GtkWidget *mainwin;
GtkWidget *playlistwin;
SkinnedWindow *main_sw;
Vis *active_vis;
Vis *mainwin_vis;
SVis *mainwin_svis;
Vis *playlistwin_vis;
gboolean mainwin_force_redraw;
gchar *mainwin_title_text;
pthread_mutex_t title_mutex = PTHREAD_MUTEX_INITIALIZER;
gint mainwin_timeout_tag;

static gboolean playing;
static gint current_time;
static gint current_length = 60000;
static gint vis_updates;
static gint vis_update_time;
static gint position_notifies;
static gint eof_calls;
static gint stop_calls;
static gint report_failures;
static gint volume_reads;
static gint time_number_calls;
static gint countdown_number_calls;
static gint shaded_calls;
static gint playlist_time_calls;
static gint progress_calls;
static gint shaded_pressed;
static gchar shaded_min[16];
static gchar shaded_sec[16];
static gint last_playlist_time;
static gint last_playlist_length;
static TimerMode last_playlist_mode;
static GList *enabled_vis_plugins;

gboolean get_input_playing(void)
{
	return playing;
}

gint input_get_time(void)
{
	return current_time;
}

GList *get_vis_enabled_list(void)
{
	return enabled_vis_plugins;
}

void input_update_vis(gint time)
{
	vis_updates++;
	vis_update_time = time;
}

void vis_playback_start(void) {}
void vis_playback_stop(void) {}
void vis_frame_set_inprocess_consumer(gboolean active) { (void) active; }
void playlist_notify_playback_position(gint time_ms)
{
	(void) time_ms;
	position_notifies++;
}
gint playlist_get_current_length(void) { return current_length; }
void playlist_eof_reached(void) { eof_calls++; }
void playlist_play(void) {}
void read_volume(gint when) { (void) when; volume_reads++; }
void mainwin_update_song_info(void) {}
void skinnedwin_draw(SkinnedWindow *window, gboolean force)
{
	(void) window;
	(void) force;
}
void playlistwin_update_list(void) {}
void output_report_init_failure(void) { report_failures++; }
OutputPlugin *get_active_output_plugin(void) { return NULL; }
void mainwin_stop_pushed(void) { stop_calls++; }
void mainwin_widget_destroyed(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
}
GtkWidget *xmms_show_message(gchar *title, gchar *text, gchar *button,
			     gboolean modal, GCallback action, gpointer data)
{
	(void) title;
	(void) text;
	(void) button;
	(void) modal;
	(void) action;
	(void) data;
	return NULL;
}

void mainwin_view_set_time_numbers(gint minus, gint ten_min, gint min,
				   gint ten_sec, gint sec)
{
	(void) minus;
	(void) ten_min;
	(void) min;
	(void) ten_sec;
	(void) sec;
	time_number_calls++;
}

void mainwin_view_set_countdown_numbers(gint ten_min, gint min,
					gint ten_sec, gint sec)
{
	(void) ten_min;
	(void) min;
	(void) ten_sec;
	(void) sec;
	countdown_number_calls++;
}

void mainwin_view_set_shaded_time_text(gchar *min, gchar *sec)
{
	g_strlcpy(shaded_min, min, sizeof (shaded_min));
	g_strlcpy(shaded_sec, sec, sizeof (shaded_sec));
	shaded_calls++;
}

gboolean mainwin_controls_shaded_progress_pressed(void)
{
	return shaded_pressed;
}

void playlistwin_set_time(gint time, gint length, TimerMode mode)
{
	last_playlist_time = time;
	last_playlist_length = length;
	last_playlist_mode = mode;
	playlist_time_calls++;
}

void mainwin_controls_set_progress(gint position, gint shaded_position)
{
	(void) position;
	(void) shaded_position;
	progress_calls++;
}

gint64 xmms_trace_span_begin(const gchar *stage, const gchar *detail)
{
	(void) stage;
	(void) detail;
	return 0;
}

void xmms_trace_span_end(const gchar *stage, gint64 started)
{
	(void) stage;
	(void) started;
}

static gint64 fake_now_us;

static gint64 fake_clock(void)
{
	return fake_now_us;
}

static Vis analyzer_vis;
static Vis playlist_vis;

static void reset_case(void)
{
	mainwin_idle_stop();
	memset(&cfg, 0, sizeof (cfg));
	cfg.vis_type = VIS_OFF;
	cfg.timer_mode = TIMER_ELAPSED;
	mainwin = NULL;
	playlistwin = NULL;
	mainwin_force_redraw = FALSE;
	mainwin_title_text = NULL;
	playing = TRUE;
	current_time = 0;
	current_length = 60000;
	vis_updates = vis_update_time = 0;
	position_notifies = eof_calls = stop_calls = report_failures = 0;
	volume_reads = 0;
	time_number_calls = countdown_number_calls = 0;
	shaded_calls = playlist_time_calls = progress_calls = 0;
	shaded_pressed = 0;
	shaded_min[0] = shaded_sec[0] = '\0';
	last_playlist_time = last_playlist_length = 0;
	last_playlist_mode = TIMER_ELAPSED;
	enabled_vis_plugins = NULL;
	memset(&analyzer_vis, 0, sizeof (analyzer_vis));
	memset(&playlist_vis, 0, sizeof (playlist_vis));
	analyzer_vis.vs_widget.visible = 1;
	playlist_vis.vs_widget.visible = 1;
	active_vis = NULL;
	mainwin_vis = &analyzer_vis;
	playlistwin_vis = &playlist_vis;
	fake_now_us = 0;
	mainwin_idle_set_clock(fake_clock);
}

static void test_cadence_constants(void)
{
	g_assert_cmpint(MAINWIN_HEARTBEAT_INTERVAL_MS, ==, 100);
	g_assert_cmpint(MAINWIN_UI_REFRESH_INTERVAL_MS, ==, 250);
	g_assert_cmpint(MAINWIN_VIS_REFRESH_INTERVAL_MS, ==, 33);
}

static void test_ui_cadence_and_allocation_free_cache(void)
{
	gint base_calls;

	reset_case();
	current_time = 12345;
	fake_now_us = 0;
	idle_func(NULL);
	g_assert_cmpint(time_number_calls, ==, 1);
	g_assert_cmpint(shaded_calls, ==, 1);
	g_assert_cmpint(playlist_time_calls, ==, 1);
	g_assert_cmpint(progress_calls, ==, 1);
	g_assert_cmpint(position_notifies, ==, 1);
	g_assert_cmpint(vis_updates, ==, 0);
	g_assert_cmpstr(shaded_min, ==, " 00");
	g_assert_cmpstr(shaded_sec, ==, "12");

	base_calls = time_number_calls + shaded_calls +
		playlist_time_calls + progress_calls;
	for (guint i = 1; i <= 9; i++)
	{
		fake_now_us = i * 100 * G_TIME_SPAN_MILLISECOND;
		idle_func(NULL);
	}
	g_assert_cmpint(position_notifies, ==, 10);
	g_assert_cmpint(time_number_calls + shaded_calls +
			playlist_time_calls + progress_calls, ==, base_calls);

	current_time = 12999;
	fake_now_us += 250 * G_TIME_SPAN_MILLISECOND;
	idle_func(NULL);
	g_assert_cmpint(time_number_calls, ==, 1);
	g_assert_cmpint(shaded_calls, ==, 1);

	current_time = 13000;
	fake_now_us += 250 * G_TIME_SPAN_MILLISECOND;
	idle_func(NULL);
	g_assert_cmpint(time_number_calls, ==, 2);
	g_assert_cmpint(shaded_calls, ==, 2);
	g_assert_cmpstr(shaded_sec, ==, "13");
	g_assert_cmpint(vis_updates, ==, 0);
}

static void test_seek_and_remaining_display(void)
{
	reset_case();
	cfg.timer_mode = TIMER_REMAINING;
	current_time = 5000;
	idle_func(NULL);
	g_assert_cmpstr(shaded_min, ==, "-00");
	g_assert_cmpstr(shaded_sec, ==, "55");
	g_assert_cmpint(progress_calls, ==, 1);
	g_assert_cmpint(playlist_time_calls, ==, 1);

	fake_now_us = 100 * G_TIME_SPAN_MILLISECOND;
	idle_func(NULL);
	g_assert_cmpint(time_number_calls, ==, 1);

	current_time = 30000;
	fake_now_us = 200 * G_TIME_SPAN_MILLISECOND;
	idle_func(NULL);
	g_assert_cmpint(time_number_calls, ==, 2);
	g_assert_cmpint(progress_calls, ==, 2);
	g_assert_cmpstr(shaded_min, ==, "-00");
	g_assert_cmpstr(shaded_sec, ==, "30");

	current_time = 1000;
	fake_now_us = 300 * G_TIME_SPAN_MILLISECOND;
	idle_func(NULL);
	g_assert_cmpint(time_number_calls, ==, 3);
	g_assert_cmpstr(shaded_sec, ==, "59");

	shaded_pressed = 1;
	current_time = 2000;
	fake_now_us = 400 * G_TIME_SPAN_MILLISECOND;
	idle_func(NULL);
	g_assert_cmpint(shaded_calls, ==, 3);
	shaded_pressed = 0;
	fake_now_us = 650 * G_TIME_SPAN_MILLISECOND;
	idle_func(NULL);
	g_assert_cmpint(shaded_calls, ==, 4);
	g_assert_cmpstr(shaded_sec, ==, "58");
}

static void test_playback_errors_and_eof_stay_on_heartbeat(void)
{
	reset_case();
	cfg.pause_between_songs = FALSE;
	current_time = -1;
	idle_func(NULL);
	g_assert_cmpint(eof_calls, ==, 1);
	g_assert_cmpint(vis_updates, ==, 0);

	current_time = -2;
	idle_func(NULL);
	g_assert_cmpint(stop_calls, ==, 1);
	g_assert_cmpint(report_failures, ==, 1);
	g_assert_cmpint(vis_updates, ==, 0);

	playing = FALSE;
	current_time = -1;
	idle_func(NULL);
	g_assert_cmpint(volume_reads, ==, 3);
}

static void test_pause_between_songs_countdown(void)
{
	reset_case();
	cfg.pause_between_songs = TRUE;
	cfg.pause_between_songs_time = 2;
	current_time = -1;
	idle_func(NULL);
	g_assert_cmpint(eof_calls, ==, 0);
	g_assert_cmpint(countdown_number_calls, ==, 1);
	g_assert_cmpint(playlist_time_calls, ==, 1);
	g_assert_cmpint(last_playlist_time, ==, 2000);
	g_assert_cmpint(last_playlist_length, ==, 0);
	g_assert_cmpint(last_playlist_mode, ==, TIMER_ELAPSED);

	fake_now_us = 1250 * G_TIME_SPAN_MILLISECOND;
	idle_func(NULL);
	g_assert_cmpint(countdown_number_calls, ==, 2);
	g_assert_cmpint(last_playlist_time, ==, 1000);
	g_assert_cmpint(eof_calls, ==, 0);

	fake_now_us = 2000 * G_TIME_SPAN_MILLISECOND;
	idle_func(NULL);
	g_assert_cmpint(eof_calls, ==, 1);
}

static void test_vis_consumer_gating_and_tick(void)
{
	reset_case();
	cfg.vis_type = VIS_ANALYZER;
	cfg.player_visible = TRUE;
	active_vis = &analyzer_vis;
	playing = TRUE;
	current_time = 1000;
	g_assert_true(mainwin_idle_vis_consumer_visible());
	g_assert_cmpint(mainwin_idle_vis_tick(NULL), ==, G_SOURCE_CONTINUE);
	g_assert_cmpint(vis_updates, ==, 1);
	g_assert_cmpint(vis_update_time, ==, 1000);

	cfg.vis_type = VIS_OFF;
	g_assert_false(mainwin_idle_vis_consumer_visible());
	vis_updates = 0;
	g_assert_cmpint(mainwin_idle_vis_tick(NULL), ==, G_SOURCE_REMOVE);
	g_assert_cmpint(vis_updates, ==, 0);

	cfg.vis_type = VIS_ANALYZER;
	cfg.player_visible = FALSE;
	g_assert_false(mainwin_idle_vis_consumer_visible());
	g_assert_cmpint(mainwin_idle_vis_tick(NULL), ==, G_SOURCE_REMOVE);
	g_assert_cmpint(vis_updates, ==, 0);

	cfg.player_visible = TRUE;
	analyzer_vis.vs_widget.visible = 0;
	g_assert_false(mainwin_idle_vis_consumer_visible());
	analyzer_vis.vs_widget.visible = 1;

	cfg.player_shaded = TRUE;
	cfg.vis_type = VIS_ANALYZER;
	cfg.player_visible = TRUE;
	g_assert_true(mainwin_idle_vis_consumer_visible());
	cfg.player_shaded = FALSE;

	active_vis = &playlist_vis;
	cfg.player_visible = FALSE;
	cfg.playlist_visible = TRUE;
	g_assert_true(mainwin_idle_vis_consumer_visible());
	cfg.playlist_visible = FALSE;
	g_assert_false(mainwin_idle_vis_consumer_visible());

	active_vis = &analyzer_vis;
	cfg.player_visible = FALSE;
	cfg.vis_type = VIS_OFF;
	enabled_vis_plugins = g_list_append(NULL, &analyzer_vis);
	g_assert_true(mainwin_idle_vis_consumer_visible());
	g_assert_cmpint(mainwin_idle_vis_tick(NULL), ==, G_SOURCE_CONTINUE);
	g_assert_cmpint(vis_updates, ==, 1);
	g_list_free(enabled_vis_plugins);
	enabled_vis_plugins = NULL;

	playing = FALSE;
	cfg.vis_type = VIS_ANALYZER;
	cfg.player_visible = TRUE;
	g_assert_cmpint(mainwin_idle_vis_tick(NULL), ==, G_SOURCE_REMOVE);
	vis_updates = 0;
	playing = TRUE;
	idle_func(NULL);
	g_assert_cmpint(vis_updates, ==, 0);
}

static void test_ui_refresh_cadence(void)
{
	static const gint expect_ticks[] = {
		0, 300, 500, 800, 1000, 1300, 1500, 1800, 2000
	};
	guint next = 0;

	reset_case();
	current_time = 12345;
	for (gint tick = 0; tick <= 2000; tick += 100)
	{
		gint before;

		fake_now_us = (gint64) tick * G_TIME_SPAN_MILLISECOND;
		mainwin_refresh_reset();
		before = time_number_calls;
		idle_func(NULL);
		if (next < G_N_ELEMENTS(expect_ticks) &&
		    tick == expect_ticks[next])
		{
			g_assert_cmpint(time_number_calls, ==, before + 1);
			next++;
		}
		else
		{
			g_assert_cmpint(time_number_calls, ==, before);
		}
	}
	g_assert_cmpuint(next, ==, G_N_ELEMENTS(expect_ticks));

	mainwin_refresh_reset();
	time_number_calls = 0;
	progress_calls = 0;
	current_time = 1000;
	fake_now_us = 2100 * G_TIME_SPAN_MILLISECOND;
	idle_func(NULL);
	g_assert_cmpint(time_number_calls, ==, 1);
	g_assert_cmpint(progress_calls, ==, 1);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/heartbeat/cadence-constants",
			test_cadence_constants);
	g_test_add_func("/heartbeat/ui-cadence-and-cache",
			test_ui_cadence_and_allocation_free_cache);
	g_test_add_func("/heartbeat/ui-refresh-cadence",
			test_ui_refresh_cadence);
	g_test_add_func("/heartbeat/seek-and-remaining-display",
			test_seek_and_remaining_display);
	g_test_add_func("/heartbeat/playback-errors-and-eof",
			test_playback_errors_and_eof_stay_on_heartbeat);
	g_test_add_func("/heartbeat/pause-between-songs-countdown",
			test_pause_between_songs_countdown);
	g_test_add_func("/heartbeat/vis-consumer-gating",
			test_vis_consumer_gating_and_tick);
	return g_test_run();
}
