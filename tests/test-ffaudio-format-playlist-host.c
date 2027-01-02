#include <pthread.h>
#include <string.h>
#include "ffaudio-format-playlist-host.h"
#include "mainwin_controls.h"
#include "mainwin_idle.h"
#include "mainwin_menu.h"
#include "mainwin_view.h"
#include "mainwin_volume.h"
#include "playlist_notify.h"
#include "playlistwin.h"
#include "skinnedwin.h"
#include "visualization.h"
#include "main_internal.h"

Config cfg;
GList *disabled_iplugins;
GList *skinlist;
PlayStatus *mainwin_playstatus;
extern struct InputPluginData *ip_data;
extern struct OutputPluginData *op_data;

InputCapture capture;
int advances;
int clears;
static int last_position = -1;
static int started;
static int song_rate, song_freq, song_nch;

#define HOST_EOF_MAX 128
static gint host_eof_opens[HOST_EOF_MAX];
static gint host_eof_write_counts[HOST_EOF_MAX];
static gint host_eof_n;

GtkWidget *mainwin;
GtkWidget *playlistwin;
SkinnedWindow *main_sw;
SkinnedWindow *equalizer_sw;
gboolean mainwin_force_redraw;
gchar *mainwin_title_text;
pthread_mutex_t title_mutex = PTHREAD_MUTEX_INITIALIZER;

Vis *active_vis;
Vis *mainwin_vis;
SVis *mainwin_svis;
Vis *playlistwin_vis;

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

void mainwin_update_song_info(void) {}
void mainwin_set_info_text(void) {}
void mainwin_set_song_info(gint rate, gint freq, gint nch)
{
	song_rate = rate;
	song_freq = freq;
	song_nch = nch;
}
void mainwin_clear_song_info(void) { clears++; }
void mainwin_disable_seekbar(void) {}
void playlistwin_update_list(void) {}
void playlistwin_check_pos_current(int pos)
{
	if (last_position >= 0 && pos != last_position)
		advances++;
	last_position = pos;
}
void equalizerwin_load_auto_preset(gchar *filename)
{
	(void) filename;
	started++;
}
void equalizerwin_apply_state(void) {}
void vis_clear_data(Vis *vis) { (void) vis; }
void svis_clear_data(SVis *vis) { (void) vis; }
void playstatus_set_status(PlayStatus *status, PStatus value)
{
	(void) status; (void) value;
}
void scan_skins(void) {}
void load_skin(const gchar *path) { (void) path; }
void read_volume(gint when)
{
	(void) when;
}
void skinnedwin_draw(SkinnedWindow *window, gboolean force)
{
	(void) window; (void) force;
}
void draw_playlist_window(gboolean force)
{
	(void) force;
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
gboolean xmms_trace_enabled(void) { return FALSE; }
void xmms_trace_stage(const gchar *stage, const gchar *detail)
{ (void) stage; (void) detail; }
void xmms_trace_stage_waited(const gchar *stage, gint64 started)
{ (void) stage; (void) started; }

void ctrlsocket_backend_plugins_changed(void) {}
void mainwin_stop_pushed(void) {}

GtkWidget *xmms_show_message(gchar *title, gchar *text, gchar *button,
			     gboolean modal, GCallback action, gpointer data)
{
	(void) title; (void) text; (void) button; (void) modal;
	(void) action; (void) data;
	return NULL;
}

GList *get_vis_enabled_list(void)
{
	return NULL;
}

static void host_vis(int time, AFormat format, int channels, int size,
		     void *data)
{
	(void) time; (void) format; (void) channels; (void) size; (void) data;
}

void add_entry(const char *path)
{
	PlaylistEntry *entry = g_new0(PlaylistEntry, 1);

	entry->filename = g_strdup(path);
	entry->length = -1;
	playlist = g_list_append(playlist, entry);
}

static int current_position(void)
{
	int pos;

	PL_LOCK();
	pos = g_list_index(playlist, playlist_current_locked());
	PL_UNLOCK();
	return pos;
}

PlaylistEntry *playlist_entry_at(int position)
{
	PlaylistEntry *entry;

	PL_LOCK();
	entry = g_list_nth_data(get_playlist(), position);
	PL_UNLOCK();
	return entry;
}

gboolean pump_until(int position, int opens, gboolean stopped)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		/* Observe the wait condition before driving EOF: a short
		 * clip can finish between polls. */
		if ((position < 0 || current_position() == position) &&
		    (opens < 0 || capture.opens == opens) &&
		    (!stopped || !get_input_playing()))
			return TRUE;
		if (get_input_playing() && input_get_time() == -1)
		{
			/* Snapshot once per open index: EOF writes for the
			 * current entry, still unset before the next open. */
			if ((host_eof_n == 0 ||
			     host_eof_opens[host_eof_n - 1] !=
			     capture.opens) &&
			    host_eof_n < HOST_EOF_MAX)
			{
				host_eof_opens[host_eof_n] = capture.opens;
				host_eof_write_counts[host_eof_n] =
					capture.writes;
				host_eof_n++;
			}
			playlist_eof_reached();
		}
		g_usleep(1000);
	}
	return FALSE;
}

gint host_eof_writes(int index)
{
	g_assert_cmpint(index, >=, 0);
	g_assert_cmpint(index, <, host_eof_n);
	return host_eof_write_counts[index];
}

gint host_eof_count(void)
{
	return host_eof_n;
}

void setup_host(InputPlugin **plugin)
{
	memset(&cfg, 0, sizeof cfg);
	last_position = -1;
	advances = clears = started = 0;
	host_eof_n = 0;
	song_rate = song_freq = song_nch = 0;
	playlist_notify_init(pthread_self());
	ip_data = g_new0(struct InputPluginData, 1);
	output_test_setup();
	/* The bare "%t" format makes a tag title the whole displayed
	 * string; untagged files fall back to the file name. */
	input_harness_set_format("%t");
	*plugin = input_harness_open_host(FFAUDIO_MODULE, &capture);
	input_harness_set_check_vis(&capture, FALSE);
	(*plugin)->set_info = playlist_set_info;
	(*plugin)->set_info_text = input_set_info_text;
	(*plugin)->add_vis_pcm = host_vis;
	ip_data->input_list = g_list_append(NULL, *plugin);
}

void teardown_host(InputPlugin *plugin)
{
	input_stop();
	playlist_clear();
	g_list_free(ip_data->input_list);
	g_free(ip_data);
	ip_data = NULL;
	input_harness_close();
	output_test_teardown();
	(void) plugin;
}

void output_test_setup(void)
{
	if (!op_data)
		op_data = g_new0(struct OutputPluginData, 1);
	g_list_free(op_data->output_list);
	op_data->output_list = g_list_append(NULL,
					     input_harness_output_plugin());
	op_data->current_output_plugin = input_harness_output_plugin();
	op_data->active_output_plugin = input_harness_output_plugin();
	op_data->failed_output_plugin = NULL;
}

void output_test_teardown(void)
{
	if (!op_data)
		return;
	g_list_free(op_data->output_list);
	op_data->output_list = NULL;
	g_free(op_data);
	op_data = NULL;
}
