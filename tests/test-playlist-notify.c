#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <glib.h>
#include <pthread.h>
#include <string.h>
#include "xmms.h"
#include "playlist_internal.h"
#include "playlist_notify.h"
#include "playlist-model-test.h"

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
void input_stop(void) { fake_input_playing = FALSE; }
int input_get_time(void)
{
	return fake_input_playing ? fake_input_time : -1;
}
void scan_skins(void) {}
void load_skin(const gchar *path) { (void) path; }


#define MAX_META_EVENTS 32
#define MAX_POS_EVENTS 64

typedef struct
{
	guint64 playback_id;
	gchar *filename;
	gchar *title;
	gint rate;
	gint freq;
	gint nch;
	gboolean cleared;
	gint64 when_us;
	gboolean on_main;
}
MetaEvent;

typedef struct
{
	MetaEvent events[MAX_META_EVENTS];
	gint count;
}
MetaCapture;

typedef struct
{
	guint64 playback_id;
	gint time_ms;
	gint64 when_us;
	gboolean on_main;
}
PosEvent;

typedef struct
{
	PosEvent events[MAX_POS_EVENTS];
	gint count;
}
PosCapture;

static GThread *test_main_thread;

static void meta_capture_free(MetaCapture *capture)
{
	gint i;

	for (i = 0; i < capture->count; i++)
	{
		g_free(capture->events[i].filename);
		g_free(capture->events[i].title);
	}
	memset(capture, 0, sizeof *capture);
}

static void on_metadata(const PlaylistNotifyMetadata *metadata,
			gpointer user_data)
{
	MetaCapture *capture = user_data;
	MetaEvent *event;

	if (capture->count >= MAX_META_EVENTS)
		return;
	event = &capture->events[capture->count++];
	memset(event, 0, sizeof *event);
	event->when_us = g_get_monotonic_time();
	event->on_main = g_thread_self() == test_main_thread;
	if (!metadata)
	{
		event->cleared = TRUE;
		return;
	}
	event->playback_id = metadata->playback_id;
	event->filename = g_strdup(metadata->filename);
	event->title = g_strdup(metadata->title);
	event->rate = metadata->rate;
	event->freq = metadata->freq;
	event->nch = metadata->nch;
}

static void on_position(const PlaylistNotifyPosition *position,
			gpointer user_data)
{
	PosCapture *capture = user_data;
	PosEvent *event;

	if (capture->count >= MAX_POS_EVENTS)
		return;
	event = &capture->events[capture->count++];
	event->playback_id = position->playback_id;
	event->time_ms = position->time_ms;
	event->when_us = g_get_monotonic_time();
	event->on_main = g_thread_self() == test_main_thread;
}

static void pump_main(void)
{
	while (g_main_context_iteration(NULL, FALSE))
		;
}

static void pump_for_ms(gint ms)
{
	gint64 deadline = g_get_monotonic_time() + ms * G_TIME_SPAN_MILLISECOND;

	while (g_get_monotonic_time() < deadline)
	{
		pump_main();
		g_usleep(1000);
	}
	pump_main();
}

static gboolean pump_until_count(gint *count, gint want, gint timeout_ms)
{
	gint64 deadline = g_get_monotonic_time() + timeout_ms * G_TIME_SPAN_MILLISECOND;

	while (*count < want && g_get_monotonic_time() < deadline)
	{
		pump_main();
		g_usleep(1000);
	}
	pump_main();
	return *count >= want;
}

static PlaylistEntry *set_current_at(gint pos)
{
	PlaylistEntry *entry;

	PL_LOCK();
	entry = g_list_nth_data(playlist, pos);
	playlist_set_current_locked(entry);
	PL_UNLOCK();
	return entry;
}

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

static void test_notify_late_decoder_callback_rejected(void)
{
	MetaCapture capture = {0};
	PlaylistNotifyToken old_token;
	guint listener;
	guint64 current_id;

	reset_state();
	add_entry("/tmp/a.mp3", "A", 1000);
	set_current_at(0);
	playlist_notify_playback_start();
	old_token = playlist_notify_token();
	playlist_notify_playback_start();
	current_id = playlist_notify_playback_id();
	g_assert_false(playlist_notify_token_current(old_token));
	listener = playlist_notify_add_metadata_listener(on_metadata, &capture);

	playlist_notify_song_info_for(old_token, 128000, 44100, 2);
	playlist_set_info("Queued", 1000, 128000, 44100, 2);
	playlist_notify_playback_start();
	pump_for_ms(30);
	g_assert_cmpint(capture.count, ==, 0);

	current_id = playlist_notify_playback_id();
	playlist_set_info("Current", 2000, 64000, 22050, 2);
	g_assert_true(pump_until_count(&capture.count, 1, 500));
	g_assert_cmpuint(capture.events[0].playback_id, ==, current_id);
	g_assert_cmpstr(capture.events[0].title, ==, "Current");
	playlist_notify_remove_metadata_listener(listener);
	meta_capture_free(&capture);
}

static void test_notify_seek_invalidates_stale_results(void)
{
	MetaCapture metadata = {0};
	PosCapture positions = {0};
	guint meta_listener, pos_listener;
	guint64 id;

	reset_state();
	add_entry("/tmp/a.mp3", "A", 5000);
	set_current_at(0);
	playlist_notify_playback_start();
	id = playlist_notify_playback_id();
	meta_listener = playlist_notify_add_metadata_listener(on_metadata,
							     &metadata);
	pos_listener = playlist_notify_add_position_listener(on_position,
							     &positions);

	playlist_set_info("Before seek", 2000, 128000, 44100, 2);
	playlist_notify_playback_position(111);
	playlist_notify_info_text_set("stale status");
	g_assert_cmpint(metadata.count, ==, 0);
	g_assert_cmpint(positions.count, ==, 0);
	playlist_notify_playback_seek();
	g_assert_cmpuint(playlist_notify_playback_id(), ==, id);
	pump_for_ms(150);
	g_assert_cmpint(metadata.count, ==, 0);
	g_assert_cmpint(positions.count, ==, 0);
	g_assert_null(applied_info_text);

	playlist_set_info("After seek", 3000, 96000, 48000, 2);
	playlist_notify_playback_position(222);
	playlist_notify_info_text_set("fresh status");
	g_assert_true(pump_until_count(&positions.count, 1, 500));
	g_assert_true(pump_until_count(&metadata.count, 1, 500));
	g_assert_cmpuint(positions.events[0].playback_id, ==, id);
	g_assert_cmpint(positions.events[0].time_ms, ==, 222);
	g_assert_cmpstr(metadata.events[0].title, ==, "After seek");
	g_assert_cmpstr(applied_info_text, ==, "fresh status");
	playlist_notify_remove_metadata_listener(meta_listener);
	playlist_notify_remove_position_listener(pos_listener);
	meta_capture_free(&metadata);
}

static void test_notify_position_coalesces_and_rate_limits(void)
{
	PosCapture capture = {0};
	guint listener;
	guint64 id;
	gint64 first_us, second_us;

	reset_state();
	add_entry("/tmp/a.mp3", "A", 5000);
	set_current_at(0);
	playlist_notify_playback_start();
	id = playlist_notify_playback_id();
	listener = playlist_notify_add_position_listener(on_position, &capture);

	playlist_notify_playback_position(100);
	playlist_notify_playback_position(200);
	playlist_notify_playback_position(300);
	g_assert_cmpint(capture.count, ==, 0);
	g_assert_true(pump_until_count(&capture.count, 1, 500));
	g_assert_cmpint(capture.count, ==, 1);
	g_assert_true(capture.events[0].on_main);
	g_assert_cmpuint(capture.events[0].playback_id, ==, id);
	g_assert_cmpint(capture.events[0].time_ms, ==, 300);
	first_us = capture.events[0].when_us;

	playlist_notify_playback_position(400);
	pump_for_ms(20);
	g_assert_cmpint(capture.count, ==, 1);
	g_assert_true(pump_until_count(&capture.count, 2, 500));
	second_us = capture.events[1].when_us;
	g_assert_cmpint(capture.events[1].time_ms, ==, 400);
	g_assert_cmpint(second_us - first_us, >=, 90000);

	playlist_notify_playback_position(500);
	playlist_notify_playback_position(600);
	playlist_notify_playback_position(700);
	g_assert_true(pump_until_count(&capture.count, 3, 500));
	pump_for_ms(20);
	g_assert_cmpint(capture.count, ==, 3);
	g_assert_cmpint(capture.events[2].time_ms, ==, 700);
	playlist_notify_remove_position_listener(listener);
}

static void test_notify_listener_disconnect(void)
{
	MetaCapture metadata = {0};
	PosCapture positions = {0};
	guint meta_listener, pos_listener;

	reset_state();
	add_entry("/tmp/a.mp3", "A", 1000);
	set_current_at(0);
	playlist_notify_playback_start();
	meta_listener = playlist_notify_add_metadata_listener(on_metadata,
							     &metadata);
	pos_listener = playlist_notify_add_position_listener(on_position,
							     &positions);
	playlist_notify_remove_metadata_listener(meta_listener);
	playlist_notify_remove_position_listener(pos_listener);

	playlist_set_info("Gone", 1000, 128000, 44100, 2);
	playlist_notify_playback_position(111);
	pump_for_ms(150);
	g_assert_cmpint(metadata.count, ==, 0);
	g_assert_cmpint(positions.count, ==, 0);
	meta_capture_free(&metadata);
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


void playlist_model_notify_register_tests(GThread *main_thread)
{
	playlist_notify_init(pthread_self());
	test_main_thread = main_thread;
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
	g_test_add_func("/playlist-model/notify-action-transitions",
			test_notify_preserves_action_transitions);
}
