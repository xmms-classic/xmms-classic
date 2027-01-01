#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <glib.h>
#include <pthread.h>
#include <string.h>
#include "xmms.h"
#include "playlist_internal.h"
#include "playlist_notify.h"
#include "playback_notify.h"
#include "playlist_transition.h"
#include "playlist-model-test.h"
#include "playlist-notify-test.h"

Config cfg;

Vis *mainwin_vis;
SVis *mainwin_svis;
Vis *playlistwin_vis;

gboolean fake_input_playing;
int fake_input_time = -1;
int info_clear_calls;
int info_text_calls;
int eq_presets;
int song_rate, song_freq, song_nch;
gchar *applied_info_text;

void mainwin_clear_song_info(void) { info_clear_calls++; }
void mainwin_set_info_text(void) { info_text_calls++; }
void mainwin_set_song_info(gint rate, gint freq, gint nch)
{
	song_rate = rate;
	song_freq = freq;
	song_nch = nch;
}
void mainwin_disable_seekbar(void) {}
void playlistwin_update_list(void) {}
void playlistwin_check_pos_current(int pos) { (void) pos; }
void equalizerwin_load_auto_preset(gchar *filename)
{
	(void) filename;
	eq_presets++;
}
void equalizerwin_apply_state(void) {}
void input_set_info_text_main(const gchar *text)
{
	g_free(applied_info_text);
	applied_info_text = g_strdup(text);
}
void vis_clear_data(Vis *vis) { (void) vis; }
void svis_clear_data(SVis *vis) { (void) vis; }
void playlist_request_info_scan(void) {}

GList *skinlist = NULL;

gboolean get_input_playing(void) { return fake_input_playing; }
void input_play(char *filename)
{
	(void) filename;
	fake_input_playing = TRUE;
}
void input_stop(void)
{
	if (fake_input_playing)
		playlist_notify_playback_stopped();
	fake_input_playing = FALSE;
}
int input_get_time(void)
{
	return fake_input_playing ? fake_input_time : -1;
}
void scan_skins(void) {}
void load_skin(const gchar *path) { (void) path; }


static void test_notify_metadata_coalesces_on_main(void)
{
	MetaCapture capture = {0};
	guint listener;
	guint64 id;

	reset_state();
	add_entry("/tmp/a.mp3", "Old", 10);
	set_current_at(0);
	playlist_notify_playback_start();
	id = playlist_notify_playback_id();
	g_assert_cmpuint(id, !=, 0);
	listener = playlist_notify_add_metadata_listener(on_metadata, &capture);

	playlist_set_info("First", 1000, 128000, 44100, 2);
	playlist_set_info("Second", 2000, 192000, 48000, 1);
	g_assert_cmpint(capture.count, ==, 0);
	g_assert_true(pump_until_count(&capture.count, 1, 500));
	pump_for_ms(20);

	g_assert_cmpint(capture.count, ==, 1);
	g_assert_true(capture.events[0].on_main);
	g_assert_cmpuint(capture.events[0].playback_id, ==, id);
	g_assert_cmpstr(capture.events[0].filename, ==, "/tmp/a.mp3");
	g_assert_cmpstr(capture.events[0].title, ==, "Second");
	g_assert_cmpint(capture.events[0].rate, ==, 192000);
	g_assert_cmpint(capture.events[0].freq, ==, 48000);
	g_assert_cmpint(capture.events[0].nch, ==, 1);
	g_assert_cmpint(song_rate, ==, 192000);
	g_assert_cmpint(song_freq, ==, 48000);
	g_assert_cmpint(song_nch, ==, 1);
	playlist_notify_remove_metadata_listener(listener);
	meta_capture_free(&capture);
}

static void test_notify_repeated_track_identity(void)
{
	MetaCapture capture = {0};
	guint listener;

	reset_state();
	add_entry("/tmp/repeat.mp3", "Repeat", 1000);
	fake_input_time = 0;
	playlist_notify_playback_start();
	playlist_notify_set_viewport(0, 0);
	listener = playlist_notify_add_metadata_listener(on_metadata, &capture);

	playlist_play();
	g_assert_true(pump_until_count(&capture.count, 1, 500));
	playlist_play();
	g_assert_true(pump_until_count(&capture.count, 2, 500));
	pump_for_ms(20);

	g_assert_cmpint(capture.count, ==, 2);
	g_assert_true(capture.events[0].on_main);
	g_assert_true(capture.events[1].on_main);
	g_assert_cmpuint(capture.events[0].playback_id, !=, 0);
	g_assert_cmpuint(capture.events[1].playback_id, !=,
			 capture.events[0].playback_id);
	g_assert_cmpstr(capture.events[0].filename, ==, "/tmp/repeat.mp3");
	g_assert_cmpstr(capture.events[1].filename, ==, "/tmp/repeat.mp3");
	g_assert_cmpstr(capture.events[0].title, ==, "Repeat");
	g_assert_cmpstr(capture.events[1].title, ==, "Repeat");
	g_assert_cmpint(eq_presets, ==, 2);
	playlist_notify_remove_metadata_listener(listener);
	meta_capture_free(&capture);
}

static gint64 fake_position_now_us;

static gint64 fake_position_clock(void)
{
	return fake_position_now_us;
}

static void test_notify_position_coalesces_and_rate_limits(void)
{
	PosCapture capture = {0};
	guint listener;
	guint source_id;
	guint64 id;

	reset_state();
	fake_position_now_us = 1000000;
	playlist_notify_set_position_clock(fake_position_clock);
	add_entry("/tmp/a.mp3", "A", 5000);
	set_current_at(0);
	playlist_notify_playback_start();
	id = playlist_notify_playback_id();
	listener = playlist_notify_add_position_listener(on_position, &capture);

	playlist_notify_playback_position(100);
	source_id = playlist_notify_position_source_id();
	g_assert_cmpuint(source_id, !=, 0);
	playlist_notify_playback_position(200);
	playlist_notify_playback_position(300);
	g_assert_cmpuint(playlist_notify_position_source_id(), ==, source_id);
	g_assert_cmpuint(playlist_notify_position_scheduled_delay_ms(), ==, 0);
	g_assert_cmpint(capture.count, ==, 0);
	g_assert_true(pump_until_count(&capture.count, 1, 1500));
	g_assert_cmpint(capture.count, ==, 1);
	g_assert_true(capture.events[0].on_main);
	g_assert_cmpuint(capture.events[0].playback_id, ==, id);
	g_assert_cmpint(capture.events[0].time_ms, ==, 300);
	g_assert_cmpuint(playlist_notify_position_source_id(), ==, source_id);

	playlist_notify_playback_position(400);
	g_assert_cmpuint(playlist_notify_position_source_id(), ==, source_id);
	g_assert_cmpuint(playlist_notify_position_scheduled_delay_ms(), ==,
			 PLAYLIST_NOTIFY_POSITION_INTERVAL_MS);
	playlist_notify_playback_position(500);
	g_assert_cmpuint(playlist_notify_position_scheduled_delay_ms(), ==,
			 PLAYLIST_NOTIFY_POSITION_INTERVAL_MS);
	g_assert_cmpint(capture.count, ==, 1);
	fake_position_now_us +=
		PLAYLIST_NOTIFY_POSITION_INTERVAL_MS * G_TIME_SPAN_MILLISECOND;
	g_assert_true(pump_until_count(&capture.count, 2, 1500));
	g_assert_cmpint(capture.events[1].time_ms, ==, 500);
	g_assert_cmpuint(playlist_notify_position_source_id(), ==, source_id);
	g_assert_cmpuint(playlist_notify_position_scheduled_delay_ms(), ==, 0);

	playlist_notify_playback_position(600);
	playlist_notify_playback_position(700);
	g_assert_cmpuint(playlist_notify_position_scheduled_delay_ms(), ==,
			 PLAYLIST_NOTIFY_POSITION_INTERVAL_MS);
	fake_position_now_us +=
		PLAYLIST_NOTIFY_POSITION_INTERVAL_MS * G_TIME_SPAN_MILLISECOND;
	g_assert_true(pump_until_count(&capture.count, 3, 1500));
	g_assert_cmpint(capture.count, ==, 3);
	g_assert_cmpint(capture.events[2].time_ms, ==, 700);
	playlist_notify_remove_position_listener(listener);
	playlist_notify_set_position_clock(NULL);
}

typedef struct
{
	PlaylistNotifyTransitionKind kind;
	guint64 playback_id;
	gint playlist_pos;
	gchar *filename;
	gchar *title;
	gint length;
	gint rate;
	gint freq;
	gint nch;
	gboolean playing;
	gboolean on_main;
}
TransitionEvent;

typedef struct
{
	TransitionEvent events[32];
	gint count;
}
TransitionCapture;

static GThread *transition_thread;

static void transition_capture_free(TransitionCapture *capture)
{
	gint i;

	for (i = 0; i < capture->count; i++)
	{
		g_free(capture->events[i].filename);
		g_free(capture->events[i].title);
	}
	memset(capture, 0, sizeof *capture);
}

static void on_transition(const PlaylistNotifyTransition *transition,
			  gpointer user_data)
{
	TransitionCapture *capture = user_data;
	TransitionEvent *event;

	if (!transition || capture->count >= 32)
		return;
	event = &capture->events[capture->count++];
	event->kind = transition->kind;
	event->playback_id = transition->playback_id;
	event->playlist_pos = transition->playlist_pos;
	event->filename = g_strdup(transition->filename);
	event->title = g_strdup(transition->title);
	event->length = transition->length;
	event->rate = transition->rate;
	event->freq = transition->freq;
	event->nch = transition->nch;
	event->playing = transition->playing;
	event->on_main = g_thread_self() == transition_thread;
}

static void test_notify_listener_disconnect(void)
{
	MetaCapture metadata = {0};
	PosCapture positions = {0};
	TransitionCapture transitions = {0};
	guint meta_listener, pos_listener, transition_listener;

	reset_state();
	add_entry("/tmp/a.mp3", "A", 1000);
	set_current_at(0);
	playlist_notify_playback_start();
	meta_listener = playlist_notify_add_metadata_listener(on_metadata,
							     &metadata);
	pos_listener = playlist_notify_add_position_listener(on_position,
							     &positions);
	transition_listener = playlist_notify_add_transition_listener(
		on_transition, &transitions);
	playlist_notify_remove_metadata_listener(meta_listener);
	playlist_notify_remove_position_listener(pos_listener);
	playlist_notify_remove_transition_listener(transition_listener);

	playlist_set_info("Gone", 1000, 128000, 44100, 2);
	playlist_notify_playback_position(111);
	playlist_notify_playback_stopped();
	pump_main();
	g_assert_cmpint(metadata.count, ==, 0);
	g_assert_cmpint(positions.count, ==, 0);
	g_assert_cmpint(transitions.count, ==, 0);
	meta_capture_free(&metadata);
	transition_capture_free(&transitions);
}

static void test_notify_transitions_preserve_rapid_order(void)
{
	TransitionCapture capture = {0};
	guint listener;

	reset_state();
	add_entry("/tmp/a.mp3", "Row A", 1000);
	add_entry("/tmp/b.mp3", "Row B", 2000);
	set_current_at(0);
	listener = playlist_notify_add_transition_listener(on_transition,
							   &capture);
	playlist_notify_playback_start();
	playlist_notify_playback_started("/tmp/a.mp3");
	playlist_set_info("Title A", 1000, 128000, 44100, 2);
	set_current_at(1);
	playlist_notify_playback_start();
	playlist_notify_playback_started("/tmp/b.mp3");
	playlist_set_info("Title B", 2000, 192000, 48000, 1);
	g_assert_cmpint(capture.count, ==, 0);
	g_assert_true(pump_until_count(&capture.count, 2, 500));
	pump_main();
	g_assert_cmpint(capture.count, ==, 2);
	g_assert_cmpint(capture.events[0].kind, ==,
			PLAYLIST_NOTIFY_TRANSITION_STARTED);
	g_assert_cmpint(capture.events[1].kind, ==,
			PLAYLIST_NOTIFY_TRANSITION_STARTED);
	g_assert_true(capture.events[0].on_main);
	g_assert_true(capture.events[1].on_main);
	g_assert_cmpuint(capture.events[0].playback_id, !=, 0);
	g_assert_cmpuint(capture.events[1].playback_id, !=,
			 capture.events[0].playback_id);
	g_assert_cmpint(capture.events[0].playlist_pos, ==, 0);
	g_assert_cmpstr(capture.events[0].filename, ==, "/tmp/a.mp3");
	g_assert_cmpstr(capture.events[0].title, ==, "Title A");
	g_assert_cmpint(capture.events[0].length, ==, 1000);
	g_assert_cmpint(capture.events[0].rate, ==, 128000);
	g_assert_cmpint(capture.events[0].freq, ==, 44100);
	g_assert_cmpint(capture.events[0].nch, ==, 2);
	g_assert_true(capture.events[0].playing);
	g_assert_cmpint(capture.events[1].playlist_pos, ==, 1);
	g_assert_cmpstr(capture.events[1].filename, ==, "/tmp/b.mp3");
	g_assert_cmpstr(capture.events[1].title, ==, "Title B");
	g_assert_cmpint(capture.events[1].length, ==, 2000);
	g_assert_cmpint(capture.events[1].rate, ==, 192000);
	g_assert_cmpint(capture.events[1].freq, ==, 48000);
	g_assert_cmpint(capture.events[1].nch, ==, 1);
	g_assert_true(capture.events[1].playing);
	playlist_notify_remove_transition_listener(listener);
	transition_capture_free(&capture);
}

static void test_notify_transition_repeated_track(void)
{
	TransitionCapture capture = {0};
	guint listener;

	reset_state();
	add_entry("/tmp/repeat.mp3", "Repeat", 1000);
	set_current_at(0);
	listener = playlist_notify_add_transition_listener(on_transition,
							   &capture);
	playlist_notify_playback_start();
	playlist_notify_playback_started("/tmp/repeat.mp3");
	g_assert_true(pump_until_count(&capture.count, 1, 500));
	playlist_notify_playback_start();
	playlist_notify_playback_started("/tmp/repeat.mp3");
	g_assert_true(pump_until_count(&capture.count, 2, 500));
	pump_main();
	g_assert_cmpint(capture.count, ==, 2);
	g_assert_cmpuint(capture.events[0].playback_id, !=, 0);
	g_assert_cmpuint(capture.events[1].playback_id, !=,
			 capture.events[0].playback_id);
	g_assert_cmpstr(capture.events[0].filename, ==, "/tmp/repeat.mp3");
	g_assert_cmpstr(capture.events[1].filename, ==, "/tmp/repeat.mp3");
	g_assert_cmpint(capture.events[0].playlist_pos, ==, 0);
	g_assert_cmpint(capture.events[1].playlist_pos, ==, 0);
	playlist_notify_remove_transition_listener(listener);
	transition_capture_free(&capture);
}

static void test_notify_transition_stop_end_order(void)
{
	TransitionCapture capture = {0};
	guint listener;

	reset_state();
	add_entry("/tmp/a.mp3", "First", 1000);
	add_entry("/tmp/b.mp3", "Last", 2000);
	set_current_at(1);
	listener = playlist_notify_add_transition_listener(on_transition,
							   &capture);
	playlist_notify_playback_start();
	playlist_notify_playback_started("/tmp/b.mp3");
	g_assert_true(pump_until_count(&capture.count, 1, 500));
	playlist_notify_playback_stopped();
	set_current_at(0);
	playlist_notify_playback_ended();
	playlist_notify_clear();
	g_assert_true(pump_until_count(&capture.count, 3, 500));
	pump_main();
	g_assert_cmpint(capture.count, ==, 3);
	g_assert_cmpint(capture.events[0].kind, ==,
			PLAYLIST_NOTIFY_TRANSITION_STARTED);
	g_assert_cmpint(capture.events[1].kind, ==,
			PLAYLIST_NOTIFY_TRANSITION_STOPPED);
	g_assert_cmpint(capture.events[2].kind, ==,
			PLAYLIST_NOTIFY_TRANSITION_ENDED);
	g_assert_cmpstr(capture.events[0].filename, ==, "/tmp/b.mp3");
	g_assert_cmpstr(capture.events[1].filename, ==, "/tmp/b.mp3");
	g_assert_cmpint(capture.events[1].playlist_pos, ==, 1);
	g_assert_false(capture.events[1].playing);
	g_assert_cmpstr(capture.events[2].filename, ==, "/tmp/a.mp3");
	g_assert_cmpint(capture.events[2].playlist_pos, ==, 0);
	g_assert_cmpstr(capture.events[2].title, ==, "First");
	g_assert_false(capture.events[2].playing);
	g_assert_true(capture.events[2].on_main);
	playlist_notify_remove_transition_listener(listener);
	transition_capture_free(&capture);
}

static void test_notify_preserves_action_transitions(void)
{
	MetaCapture capture = {0};
	guint listener;

	reset_state();
	add_entry("/tmp/a.mp3", "A", 1000);
	set_current_at(0);
	playlist_notify_playback_start();
	listener = playlist_notify_add_metadata_listener(on_metadata, &capture);

	playlist_set_info("Before clear", 1000, 128000, 44100, 2);
	playlist_notify_clear();
	g_assert_cmpint(capture.count, ==, 1);
	g_assert_true(capture.events[0].cleared);
	g_assert_true(capture.events[0].on_main);
	g_assert_cmpint(info_clear_calls, ==, 1);
	pump_for_ms(20);
	g_assert_cmpint(capture.count, ==, 1);

	playlist_set_info("After clear", 1500, 64000, 22050, 2);
	g_assert_true(pump_until_count(&capture.count, 2, 500));
	g_assert_false(capture.events[1].cleared);
	g_assert_cmpstr(capture.events[1].title, ==, "After clear");
	playlist_notify_clear();
	playlist_notify_clear();
	g_assert_cmpint(capture.count, ==, 4);
	g_assert_true(capture.events[2].cleared);
	g_assert_true(capture.events[3].cleared);
	g_assert_cmpint(info_clear_calls, ==, 3);
	playlist_notify_remove_metadata_listener(listener);
	meta_capture_free(&capture);
}

static void test_notify_listener_snapshot_reuse(void)
{
	PosCapture first = {0}, second = {0};
	guint id = playlist_notify_add_position_listener(on_position, &first);
	guint other = playlist_notify_add_position_listener(on_position, &second);
	gconstpointer snap = playback_notify_position_listener_snapshot();
	for (gint i = 0; i < 10; i++)
		playback_notify_dispatch_position(&(PlaylistNotifyPosition){0});
	g_assert_true(playback_notify_position_listener_snapshot() == snap);
	playlist_notify_remove_position_listener(id);
	playback_notify_dispatch_position(&(PlaylistNotifyPosition){0});
	playlist_notify_remove_position_listener(other);
	g_assert_true(first.count == 10 && second.count == 11);
	g_assert_null(playback_notify_position_listener_snapshot());
}

void playlist_model_notify_register_tests(GThread *main_thread)
{
	playlist_notify_init(pthread_self());
	playlist_notify_test_set_main_thread(main_thread);
	transition_thread = g_thread_self();
	g_test_add_func("/playlist-model/notify-metadata-coalesces-on-main",
			test_notify_metadata_coalesces_on_main);
	g_test_add_func("/playlist-model/notify-repeated-track-identity",
			test_notify_repeated_track_identity);
	g_test_add_func("/playlist-model/notify-late-decoder-callback-rejected",
			test_notify_late_decoder_callback_rejected);
	g_test_add_func("/playlist-model/notify-seek-invalidates-stale",
			test_notify_seek_invalidates_stale_results);
	g_test_add_func("/playlist-model/notify-position-rate-limited",
			test_notify_position_coalesces_and_rate_limits);
	g_test_add_func("/playlist-model/notify-listener-disconnect",
			test_notify_listener_disconnect);
	g_test_add_func("/playlist-model/notify-listener-snapshot-reuse",
			test_notify_listener_snapshot_reuse);
	g_test_add_func("/playlist-model/notify-transitions-rapid-order",
			test_notify_transitions_preserve_rapid_order);
	g_test_add_func("/playlist-model/notify-transition-repeated-track",
			test_notify_transition_repeated_track);
	g_test_add_func("/playlist-model/notify-transition-stop-end-order",
			test_notify_transition_stop_end_order);
	g_test_add_func("/playlist-model/notify-action-transitions",
			test_notify_preserves_action_transitions);
}
