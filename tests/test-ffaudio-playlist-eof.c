#include <string.h>
#include "ffaudio-playlist-test.h"
#include "mainwin_controls.h"
#include "mainwin_menu.h"
#include "mainwin_view.h"
#include "mainwin_volume.h"
#include "playlistwin.h"
#include "skinnedwin.h"
#include "visualization.h"
#include "main_internal.h"

GtkWidget *mainwin;
GtkWidget *playlistwin;
SkinnedWindow *main_sw;
SkinnedWindow *equalizer_sw;
gboolean mainwin_force_redraw;
gchar *mainwin_title_text;
pthread_mutex_t title_mutex = PTHREAD_MUTEX_INITIALIZER;

void mainwin_widget_destroyed(GtkWidget *widget, gpointer data)
{
	(void) widget;
	(void) data;
}

void mainwin_view_set_countdown_numbers(gint ten_min, gint min,
					gint ten_sec, gint sec)
{
	(void) ten_min; (void) min; (void) ten_sec; (void) sec;
}

gboolean mainwin_controls_shaded_progress_pressed(void) { return FALSE; }

void mainwin_view_set_shaded_time_text(gchar *min, gchar *sec)
{
	(void) min; (void) sec;
}

void playlistwin_set_time(gint time, gint length, TimerMode mode)
{
	(void) time; (void) length; (void) mode;
}

void mainwin_controls_set_progress(gint position, gint shaded_position)
{
	(void) position; (void) shaded_position;
}

void mainwin_view_set_time_numbers(gint minus, gint ten_min, gint min,
				   gint ten_sec, gint sec)
{
	(void) minus; (void) ten_min; (void) min; (void) ten_sec; (void) sec;
}

static guint idle_draws, idle_playlist_draws, idle_volume_reads;

void mainwin_update_song_info(void) {}
void read_volume(gint when)
{
	(void) when;
	idle_volume_reads++;
}
void skinnedwin_draw(SkinnedWindow *window, gboolean force)
{
	(void) window; (void) force;
	idle_draws++;
}
void draw_playlist_window(gboolean force)
{
	(void) force;
	idle_playlist_draws++;
}
void vis_playback_start(void) {}
void vis_playback_stop(void) {}
void vis_send_data(gint16 pcm_data[2][512], int nch, int length)
{
	(void) pcm_data; (void) nch; (void) length;
}
gint64 xmms_trace_span_begin(const gchar *stage, const gchar *detail)
{
	(void) stage; (void) detail;
	return 0;
}
void xmms_trace_span_end(const gchar *stage, gint64 started)
{
	(void) stage; (void) started;
}

typedef struct
{
	guint runs;
}
IdleFlood;

static IdleFlood idle_flood;

static gboolean idle_flood_cb(gpointer data)
{
	IdleFlood *flood = data;
	gint64 until = g_get_monotonic_time() +
		G_TIME_SPAN_MILLISECOND / 5;

	while (g_get_monotonic_time() < until)
		g_thread_yield();
	flood->runs++;
	return G_SOURCE_CONTINUE;
}

static gboolean pump_eof_with_flood(guint *opens_seen,
				    gboolean *reached_second)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (g_get_monotonic_time() < deadline)
	{
		g_main_context_iteration(NULL, FALSE);
		idle_func(NULL);
		if (capture.opens >= 2 && current_title() &&
		    strcmp(current_title(), "Host - Second") == 0)
			*reached_second = TRUE;
		if (*reached_second && !get_input_playing())
		{
			*opens_seen = capture.opens;
			return TRUE;
		}
		g_usleep(100);
	}
	return FALSE;
}

static void test_eof_advances_during_idle_flood(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-eof-flood");
	GByteArray *first_pcm, *second_pcm;
	InputPlugin *plugin;
	GSource *source;
	guint source_id;
	guint opens_seen = 0;
	gboolean reached_second = FALSE;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *first = encode_track(ctx, "first.wav", 4800, 440,
					       "First", &first_pcm);
	g_autofree gchar *second = encode_track(ctx, "second.wav", 4800, 660,
						"Second", &second_pcm);
	setup_host(&plugin);
	add_entry(first);
	add_entry(second);
	idle_draws = 0;
	idle_playlist_draws = 0;
	idle_volume_reads = 0;
	memset(&idle_flood, 0, sizeof (idle_flood));
	source = g_idle_source_new();
	g_source_set_priority(source, G_PRIORITY_DEFAULT_IDLE);
	g_source_set_callback(source, idle_flood_cb, &idle_flood, NULL);
	source_id = g_source_attach(source, NULL);
	g_source_unref(source);
	playlist_play();
	{
		gboolean done = pump_eof_with_flood(&opens_seen,
						     &reached_second);

		g_assert_true(done);
	}
	g_assert_cmpuint(idle_flood.runs, >, 0);
	g_assert_cmpuint(opens_seen, ==, 2);
	g_assert_true(reached_second);
	g_assert_cmpuint(capture.opens, ==, 2);
	g_assert_cmpuint(idle_draws, ==, 0);
	g_assert_cmpuint(idle_playlist_draws, ==, 0);
	g_assert_cmpuint(idle_volume_reads, >, 0);
	g_source_remove(source_id);
	mainwin_force_redraw = TRUE;
	idle_func(NULL);
	g_assert_cmpuint(idle_draws, ==, 1);
	g_assert_false(mainwin_force_redraw);
	teardown_host(plugin);
	g_byte_array_unref(first_pcm);
	g_byte_array_unref(second_pcm);
}

void playlist_ffaudio_eof_register_tests(void)
{
	g_test_add_func("/ffaudio-playlist/eof-during-idle-flood",
			test_eof_advances_during_idle_flood);
}
