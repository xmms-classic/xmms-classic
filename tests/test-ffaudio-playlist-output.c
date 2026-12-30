#include <string.h>
#include "ffaudio-playlist-test.h"
#include "mainwin_idle.h"
#include "xmms.h"

extern struct OutputPluginData *op_data;

static gchar *shown_title, *shown_text, *shown_button;
static GCallback shown_action;
static gpointer shown_action_data;
static gint stop_pushed_calls;
static gint plugin_changed_calls;

void ctrlsocket_backend_plugins_changed(void)
{
	plugin_changed_calls++;
}

GtkWidget *xmms_show_message(gchar *title, gchar *text, gchar *button,
			     gboolean modal, GCallback action, gpointer data)
{
	g_free(shown_title);
	g_free(shown_text);
	g_free(shown_button);
	shown_title = g_strdup(title);
	shown_text = g_strdup(text);
	shown_button = g_strdup(button);
	shown_action = action;
	shown_action_data = data;
	(void) modal;
	return NULL;
}

void mainwin_stop_pushed(void)
{
	stop_pushed_calls++;
}

typedef struct
{
	gint opens, closes, pauses, flushes, writes;
	gint flush_time, pause_state, fail_open;
	gint output_ms, written_ms, capacity;
	gint volume_sets, volume_l, volume_r;
	gint output_time_calls, written_time_calls;
} AltOutput;

static AltOutput alt;

static void reset_alt_output(void)
{
	memset(&alt, 0, sizeof alt);
	alt.volume_l = alt.volume_r = -1;
}

static int alt_open(AFormat format, int rate, int channels)
{
	(void) format;
	(void) rate;
	(void) channels;
	g_atomic_int_inc(&alt.opens);
	alt.pause_state = 0;
	return !alt.fail_open;
}

static void alt_write(void *ptr, int length)
{
	(void) ptr;
	(void) length;
	g_atomic_int_inc(&alt.writes);
}

static void alt_close(void)
{
	g_atomic_int_inc(&alt.closes);
}

static void alt_flush(int time)
{
	alt.flushes++;
	alt.flush_time = time;
	alt.output_ms = time;
}

static void alt_pause(short paused)
{
	alt.pauses++;
	alt.pause_state = paused;
}

static int alt_free(void)
{
	return alt.capacity;
}

static int alt_playing(void)
{
	return alt.writes > 0;
}

static int alt_output_time(void)
{
	alt.output_time_calls++;
	return alt.output_ms;
}

static int alt_written_time(void)
{
	alt.written_time_calls++;
	return alt.written_ms ? alt.written_ms : alt.output_ms;
}

static void alt_get_volume(int *l, int *r)
{
	*l = alt.volume_l;
	*r = alt.volume_r;
}

static void alt_set_volume(int l, int r)
{
	alt.volume_sets++;
	alt.volume_l = l;
	alt.volume_r = r;
}

static OutputPlugin alt_output = {
	.description = "alternate fixture output",
	.get_volume = alt_get_volume,
	.set_volume = alt_set_volume,
	.open_audio = alt_open,
	.write_audio = alt_write,
	.close_audio = alt_close,
	.flush = alt_flush,
	.pause = alt_pause,
	.buffer_free = alt_free,
	.buffer_playing = alt_playing,
	.output_time = alt_output_time,
	.written_time = alt_written_time,
};

void output_test_setup(void)
{
	if (!op_data)
		op_data = g_new0(struct OutputPluginData, 1);
	g_list_free(op_data->output_list);
	op_data->output_list = g_list_append(NULL, input_harness_output_plugin());
	op_data->output_list = g_list_append(op_data->output_list, &alt_output);
	op_data->current_output_plugin = input_harness_output_plugin();
	op_data->active_output_plugin = input_harness_output_plugin();
	op_data->failed_output_plugin = NULL;
	plugin_changed_calls = 0;
	reset_alt_output();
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

static gboolean wait_alt_opens(int target)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (g_get_monotonic_time() < deadline)
	{
		if (alt.opens >= target)
			return TRUE;
		g_usleep(1000);
	}
	return FALSE;
}

static void test_active_output_controls_route_to_active(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-active-output");
	GByteArray *expected_pcm;
	InputPlugin *plugin;
	int left, right;

	audio_fixture_begin_case(ctx, "active-output");
	g_autofree gchar *track = encode_track(ctx, "track.wav", 48000, 440,
					       "Track", &expected_pcm);
	setup_host(&plugin);
	input_harness_set_capacity(&capture, 0);
	input_harness_set_output_clock(&capture, 321);
	add_entry(track);
	playlist_play();
	g_assert_cmpint(capture.opens, ==, 1);
	g_assert_true(get_input_playing());
	input_harness_wait_for(&capture.polls, 1, "active output feed");
	g_assert_true(get_active_output_plugin() ==
		      input_harness_output_plugin());
	g_assert_true(get_current_output_plugin() ==
		      input_harness_output_plugin());

	set_current_output_plugin(1);
	g_assert_true(get_current_output_plugin() == &alt_output);
	g_assert_true(get_active_output_plugin() ==
		      input_harness_output_plugin());
	g_assert_cmpint(alt.opens, ==, 0);

	input_set_volume(33, 44);
	input_get_volume(&left, &right);
	g_assert_cmpint(left, ==, 33);
	g_assert_cmpint(right, ==, 44);
	g_assert_cmpint(capture.volume_sets, ==, 1);
	g_assert_cmpint(alt.volume_sets, ==, 0);

	input_pause();
	g_assert_true(capture.paused);
	g_assert_cmpint(alt.pauses, ==, 0);
	input_pause();
	g_assert_false(capture.paused);

	input_seek(0);
	input_harness_wait_flush(&capture, 0, "active output seek");
	g_assert_cmpint(alt.flushes, ==, 0);
	g_assert_cmpint(input_get_time(), ==, 321);
	g_assert_cmpint(alt.output_time_calls, ==, 0);

	input_stop();
	g_assert_cmpint(capture.closes, ==, 1);

	alt.output_ms = 654;
	alt.capacity = 0;
	plugin_changed_calls = 0;
	playlist_play();
	g_assert_true(wait_alt_opens(1));
	g_assert_cmpint(plugin_changed_calls, ==, 1);
	g_assert_true(get_active_output_plugin() == &alt_output);
	g_assert_true(get_current_output_plugin() == &alt_output);
	g_assert_cmpint(capture.opens, ==, 1);
	g_assert_cmpint(input_get_time(), ==, 654);
	g_assert_cmpint(alt.output_time_calls, >, 0);

	input_pause();
	g_assert_cmpint(alt.pauses, ==, 1);
	g_assert_cmpint(alt.pause_state, ==, TRUE);
	input_pause();
	g_assert_cmpint(alt.pause_state, ==, FALSE);

	input_set_volume(55, 66);
	input_get_volume(&left, &right);
	g_assert_cmpint(left, ==, 55);
	g_assert_cmpint(right, ==, 66);
	g_assert_cmpint(alt.volume_sets, ==, 1);
	g_assert_cmpint(capture.volume_sets, ==, 1);

	input_seek(2);
	{
		gint64 deadline = g_get_monotonic_time() +
			G_TIME_SPAN_SECOND;

		while (alt.flushes == 0 && g_get_monotonic_time() < deadline)
			g_usleep(1000);
	}
	g_assert_cmpint(alt.flushes, ==, 1);
	g_assert_cmpint(alt.flush_time, ==, 2000);

	input_stop();
	g_assert_cmpint(alt.closes, ==, 1);
	teardown_host(plugin);
	g_byte_array_unref(expected_pcm);
}

static void test_open_failure_reports_and_recovers_without_rerouting(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-open-failure");
	GByteArray *expected_pcm;
	InputPlugin *plugin;

	audio_fixture_begin_case(ctx, "open-failure");
	g_autofree gchar *track = encode_track(ctx, "track.wav", 4800, 440,
					       "Track", &expected_pcm);
	setup_host(&plugin);
	add_entry(track);
	set_current_output_plugin(1);
	alt.fail_open = TRUE;
	alt.output_ms = 123;
	playlist_play();
	g_assert_cmpint(input_get_time(), ==, -2);
	g_assert_cmpint(alt.opens, ==, 1);
	g_assert_cmpint(capture.opens, ==, 0);

	stop_pushed_calls = 0;
	plugin_changed_calls = 0;
	idle_func(NULL);
	g_assert_cmpint(stop_pushed_calls, ==, 1);
	g_assert_cmpint(plugin_changed_calls, ==, 1);
	g_assert_cmpstr(shown_title, ==, "Couldn't open audio");
	g_assert_nonnull(shown_text);
	g_assert_nonnull(strstr(shown_text, "alternate fixture output"));
	g_assert_nonnull(strstr(shown_text, "selection"));
	g_assert_nonnull(shown_button);
	g_assert_nonnull(shown_action);
	g_assert_true(output_init_failed());
	g_assert_true(get_active_output_plugin() == &alt_output);
	g_assert_true(get_current_output_plugin() == &alt_output);
	g_assert_cmpint(capture.opens, ==, 0);

	input_stop();

	set_current_output_plugin(0);
	g_assert_true(get_current_output_plugin() ==
		      input_harness_output_plugin());
	g_assert_true(get_active_output_plugin() == &alt_output);
	g_assert_true(output_init_failed());
	g_assert_cmpint(capture.opens, ==, 0);

	input_harness_set_capacity(&capture, 0);
	input_harness_set_output_clock(&capture, 246);
	plugin_changed_calls = 0;
	playlist_play();
	g_assert_cmpint(capture.opens, ==, 1);
	g_assert_cmpint(plugin_changed_calls, ==, 1);
	g_assert_true(get_active_output_plugin() ==
		      input_harness_output_plugin());
	g_assert_false(output_init_failed());
	g_assert_cmpint(input_get_time(), ==, 246);
	g_assert_cmpint(alt.opens, ==, 1);
	input_stop();

	set_current_output_plugin(1);
	alt.fail_open = FALSE;
	alt.output_ms = 888;
	alt.capacity = 0;
	playlist_play();
	g_assert_true(wait_alt_opens(2));
	g_assert_true(get_active_output_plugin() == &alt_output);
	g_assert_true(get_current_output_plugin() == &alt_output);
	g_assert_false(output_init_failed());
	g_assert_cmpint(input_get_time(), ==, 888);
	g_assert_cmpint(capture.opens, ==, 1);
	input_stop();

	teardown_host(plugin);
	g_byte_array_unref(expected_pcm);
}

void output_test_register_tests(void)
{
	g_test_add_func("/ffaudio-playlist/active-output-controls",
			test_active_output_controls_route_to_active);
	g_test_add_func("/ffaudio-playlist/open-failure-recovery",
			test_open_failure_reports_and_recovers_without_rerouting);
}
