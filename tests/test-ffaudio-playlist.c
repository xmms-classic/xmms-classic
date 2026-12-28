#include <glib/gstdio.h>
#include "audio-fixture.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "xmms.h"
#include "playlist_internal.h"
#include "playlist_notify.h"
#include "libxmms/util.h"
#include "ffaudio-playlist-test.h"

Config cfg;
GList *disabled_iplugins;
GList *skinlist;
PlayStatus *mainwin_playstatus;
extern struct InputPluginData *ip_data;

InputCapture capture;
static int last_position = -1;
static int advances;
int clears;
static int started;
static int song_rate, song_freq, song_nch;
GThread *host_thread;

Vis *mainwin_vis;
SVis *mainwin_svis;
Vis *playlistwin_vis;

gboolean xmms_trace_enabled(void) { return FALSE; }
void xmms_trace_stage(const gchar *stage, const gchar *detail)
{ (void) stage; (void) detail; }
void xmms_trace_stage_waited(const gchar *stage, gint64 started)
{ (void) stage; (void) started; }

OutputPlugin *get_current_output_plugin(void)
{
	return input_harness_output_plugin();
}

GtkWidget *xmms_show_message(gchar *title, gchar *text, gchar *button,
			     gboolean modal, GCallback action, gpointer data)
{
	(void) title; (void) text; (void) button; (void) modal;
	(void) action; (void) data;
	return NULL;
}

void mainwin_stop_pushed(void) {}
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
void playlist_generate_shuffle_list(void) {}
void __playlist_generate_shuffle_list(void) {}
void playlist_request_info_scan(void) {}

static void host_vis(int time, AFormat format, int channels, int size, void *data)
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
	PL_LOCK();
	int pos = g_list_index(playlist, playlist_current_locked());
	PL_UNLOCK();
	return pos;
}

const char *current_title(void)
{
	PL_LOCK();
	PlaylistEntry *entry = playlist_current_locked();
	const char *title = entry ? entry->title : NULL;
	PL_UNLOCK();
	return title;
}

gchar *encode_track(AudioFixtureContext *ctx, const char *name,
			   guint frames, double frequency, const char *title,
			   GByteArray **expected)
{
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, frequency);
	g_autofree gchar *tags = g_strdup_printf(
		"-metadata artist=Host -metadata title=%s", title);
	gchar *path = audio_fixture_encode_custom(
		ctx, &spec, name, "pcm_s16le", "-ac 1 -c:a pcm_s16le -f wav",
		tags, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	gsize bytes = 0;
	g_autofree gint16 *samples = audio_fixture_render_pcm(&spec, &bytes);
	*expected = g_byte_array_new();
	g_byte_array_append(*expected, (guint8 *) samples, bytes);
	return path;
}

static GByteArray *capture_track(const char *path)
{
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->play_file((char *)path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	GByteArray *copy = g_byte_array_new();

	g_byte_array_append(copy, audio.pcm->data, audio.pcm->len);
	input_harness_close();
	return copy;
}

static gchar *encode_aac_track(AudioFixtureContext *ctx, const char *name,
			       const char *options, guint frames,
			       const char *title, GByteArray **expected,
			       GError **error)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 550.0);
	g_autofree gchar *tags = g_strdup_printf(
		"-metadata artist=Host -metadata title=%s", title);
	gchar *path = audio_fixture_encode_custom(
		ctx, &spec, name, "aac", options, tags, error);

	g_assert_no_error(error ? *error : NULL);
	*expected = capture_track(path);
	return path;
}

static gchar *reject_track(AudioFixtureContext *ctx, const char *name)
{
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), name, NULL);
	gboolean written = g_file_set_contents(path, "RIFF\x24\x00\x00\x00WAVEfmt ",
					       16, NULL);

	g_assert_true(written);
	return g_strdup(path);
}

gboolean pump_until(int position, int opens, gboolean stopped)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (g_get_monotonic_time() < deadline)
	{
		while (g_main_context_iteration(NULL, FALSE))
			;
		if (get_input_playing() && input_get_time() == -1)
			playlist_eof_reached();
		if ((position < 0 || current_position() == position) &&
		    (opens < 0 || capture.opens == opens) &&
		    (!stopped || !get_input_playing()))
			return TRUE;
		g_usleep(1000);
	}
	return FALSE;
}

void setup_host(InputPlugin **plugin)
{
	memset(&cfg, 0, sizeof cfg);
	last_position = -1;
	advances = clears = started = 0;
	song_rate = song_freq = song_nch = 0;
	host_thread = g_thread_self();
	playlist_notify_init(pthread_self());
	ip_data = g_new0(struct InputPluginData, 1);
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
	(void) plugin;
}

static void assert_pcm(GByteArray *actual, GByteArray *expected)
{
	g_assert_cmpuint(actual->len, ==, expected->len);
	g_assert_cmpmem(actual->data, actual->len, expected->data, expected->len);
}

static void test_good_unusual_good(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-unusual");
	GError *error = NULL;
	GByteArray *first_pcm, *middle_pcm, *last_pcm;
	InputPlugin *plugin;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *first = encode_track(ctx, "first.wav", 4800, 440,
					       "First", &first_pcm);
	g_autofree gchar *middle = encode_track(ctx, "middle.wav", 4800, 550,
						"Middle", &middle_pcm);
	g_autofree gchar *last = encode_track(ctx, "last.wav", 4800, 660,
					      "Last", &last_pcm);
	g_autofree gchar *unusual = audio_fixture_derive(
		ctx, middle, "unusual.wav", AUDIO_FIXTURE_EDIT_TRAILING_DATA,
		313, 0x29u, &error);
	g_assert_no_error(error);
	g_assert_nonnull(unusual);
	setup_host(&plugin);
	add_entry(first);
	add_entry(unusual);
	add_entry(last);
	playlist_play();
	g_assert_true(pump_until(1, 2, FALSE));
	g_assert_cmpint(advances, ==, 1);
	g_assert_cmpstr(current_title(), ==, "Host - Middle");
	g_assert_true(pump_until(2, 3, FALSE));
	g_assert_cmpint(advances, ==, 2);
	g_assert_cmpstr(current_title(), ==, "Host - Last");
	g_assert_true(pump_until(-1, -1, TRUE));
	g_assert_cmpint(clears, ==, 1);
	g_assert_cmpint(capture.opens, ==, 3);
	GByteArray *expected = g_byte_array_new();
	g_byte_array_append(expected, first_pcm->data, first_pcm->len);
	g_byte_array_append(expected, middle_pcm->data, middle_pcm->len);
	g_byte_array_append(expected, last_pcm->data, last_pcm->len);
	assert_pcm(capture.pcm, expected);
	g_byte_array_unref(expected);
	g_byte_array_unref(first_pcm);
	g_byte_array_unref(middle_pcm);
	g_byte_array_unref(last_pcm);
	teardown_host(plugin);
}

static void test_good_rejected_good(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-rejected");
	GByteArray *first_pcm, *last_pcm;
	InputPlugin *plugin;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *first = encode_track(ctx, "first.wav", 4800, 440,
					       "First", &first_pcm);
	g_autofree gchar *rejected = reject_track(ctx, "rejected.wav");
	g_autofree gchar *last = encode_track(ctx, "last.wav", 4800, 660,
					      "Last", &last_pcm);
	setup_host(&plugin);
	add_entry(first);
	add_entry(rejected);
	add_entry(last);
	playlist_play();
	g_assert_true(pump_until(2, 2, FALSE));
	g_assert_cmpint(advances, ==, 2);
	g_assert_cmpstr(current_title(), ==, "Host - Last");
	g_assert_true(pump_until(-1, -1, TRUE));
	g_assert_cmpint(clears, ==, 1);
	g_assert_cmpint(capture.opens, ==, 2);
	GByteArray *expected = g_byte_array_new();
	g_byte_array_append(expected, first_pcm->data, first_pcm->len);
	g_byte_array_append(expected, last_pcm->data, last_pcm->len);
	assert_pcm(capture.pcm, expected);
	g_byte_array_unref(expected);
	g_byte_array_unref(first_pcm);
	g_byte_array_unref(last_pcm);
	teardown_host(plugin);
}

static void test_all_invalid_terminates(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-invalid");
	InputPlugin *plugin;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *first = reject_track(ctx, "first.wav");
	g_autofree gchar *second = reject_track(ctx, "second.wav");
	setup_host(&plugin);
	add_entry(first);
	add_entry(second);
	input_set_info_text(g_strdup("stale metadata"));
	playlist_play();
	g_assert_true(pump_until(-1, 0, TRUE));
	g_assert_cmpint(clears, ==, 1);
	g_assert_cmpint(started, ==, 0);
	g_assert_cmpint(capture.opens, ==, 0);
	g_assert_cmpint(capture.info_calls, ==, 0);
	g_assert_cmpuint(capture.pcm->len, ==, 0);
	g_assert_null(current_title());
	g_assert_null(input_get_info_text());
	for (guint i = 0; i < 20; i++)
	{
		g_assert_false(get_input_playing());
		g_assert_cmpint(input_get_time(), ==, -1);
		g_usleep(1000);
	}
	g_assert_cmpint(clears, ==, 1);
	g_assert_cmpint(capture.opens, ==, 0);
	teardown_host(plugin);
}

static void test_stuck_output_advances_once(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-stuck");
	GByteArray *first_pcm, *second_pcm;
	InputPlugin *plugin;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *first = encode_track(ctx, "first.wav", 4800, 440,
					       "First", &first_pcm);
	g_autofree gchar *second = encode_track(ctx, "second.wav", 7200, 660,
						"Second", &second_pcm);
	setup_host(&plugin);
	input_harness_set_busy(&capture, TRUE);
	add_entry(first);
	add_entry(second);
	playlist_play();
	g_assert_true(pump_until(1, 2, FALSE));
	g_assert_cmpint(advances, ==, 1);
	g_assert_cmpint(capture.opens, ==, 2);
	g_assert_cmpstr(current_title(), ==, "Host - Second");
	g_assert_true(pump_until(-1, -1, TRUE));
	g_assert_cmpint(advances, ==, 1);
	g_assert_cmpint(clears, ==, 1);
	g_assert_cmpint(capture.opens, ==, 2);
	GByteArray *expected = g_byte_array_new();
	g_byte_array_append(expected, first_pcm->data, first_pcm->len);
	g_byte_array_append(expected, second_pcm->data, second_pcm->len);
	assert_pcm(capture.pcm, expected);
	g_byte_array_unref(expected);
	g_byte_array_unref(first_pcm);
	g_byte_array_unref(second_pcm);
	teardown_host(plugin);
}

static void test_aac_trailing(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-aac");
	GError *error = NULL;
	GByteArray *first_pcm, *aac_pcm, *last_pcm;
	InputPlugin *plugin;

	audio_fixture_begin_case(ctx, "sequence");
	g_autofree gchar *first = encode_track(ctx, "first.wav", 4800, 440,
					       "First", &first_pcm);
	g_autofree gchar *clean = encode_aac_track(
		ctx, "middle.m4a",
		"-ac 1 -c:a aac -movflags +faststart -f ipod",
		48000, "Middle", &aac_pcm, &error);
	g_assert_no_error(error);
	g_autofree gchar *middle = audio_fixture_derive(
		ctx, clean, "trailing.m4a", AUDIO_FIXTURE_EDIT_TRAILING_DATA,
		4096, 0x30u, &error);
	g_assert_no_error(error);
	g_autofree gchar *last = encode_track(ctx, "last.wav", 4800, 660,
					      "Last", &last_pcm);
	setup_host(&plugin);
	add_entry(first);
	add_entry(middle);
	add_entry(last);
	playlist_play();
	g_assert_true(pump_until(1, 2, FALSE));
	g_assert_cmpint(advances, ==, 1);
	g_assert_cmpstr(current_title(), ==, "Host - Middle");
	g_assert_true(pump_until(2, 3, FALSE));
	g_assert_cmpint(advances, ==, 2);
	g_assert_cmpstr(current_title(), ==, "Host - Last");
	g_assert_true(pump_until(-1, -1, TRUE));
	g_assert_cmpint(clears, ==, 1);
	g_assert_cmpint(capture.opens, ==, 3);
	GByteArray *expected = g_byte_array_new();

	g_byte_array_append(expected, first_pcm->data, first_pcm->len);
	g_byte_array_append(expected, aac_pcm->data, aac_pcm->len);
	g_byte_array_append(expected, last_pcm->data, last_pcm->len);
	assert_pcm(capture.pcm, expected);
	g_assert_cmpuint(aac_pcm->len, ==, 48000 * sizeof(gint16));
	g_byte_array_unref(expected);
	g_byte_array_unref(first_pcm);
	g_byte_array_unref(aac_pcm);
	g_byte_array_unref(last_pcm);
	teardown_host(plugin);
}


static gboolean wait_for_paused_feed(InputCapture *audio)
{
	gint64 deadline = g_get_monotonic_time() + G_TIME_SPAN_SECOND;

	while (g_get_monotonic_time() < deadline)
	{
		if (g_atomic_int_get(&audio->writes) > 0 ||
		    audio->vis->len > 0 || audio->pcm->len > 0)
			return TRUE;
		g_usleep(1000);
	}
	return FALSE;
}

static void test_vis_feed_pause_and_decode_ahead(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playlist-vis-feed");
	GByteArray *expected_pcm;
	InputCapture audio;
	InputPlugin *plugin;
	guint paused_len;

	audio_fixture_begin_case(ctx, "vis-feed");
	g_autofree gchar *track = encode_track(ctx, "feed.wav",
					      48000, 440, "Feed",
					      &expected_pcm);
	plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	input_harness_set_capacity(&audio, 0);
	input_harness_set_output_clock(&audio, 100);
	input_harness_set_written_clock(&audio, 500);
	plugin->play_file(track);
	input_harness_wait_for(&audio.polls, 1, "decoder blocked on output");
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	input_harness_set_capacity(&audio, 1 << 20);
	g_assert_false(wait_for_paused_feed(&audio));
	paused_len = audio.vis->len;
	g_assert_cmpuint(paused_len, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);

	plugin->pause(FALSE);
	g_assert_false(audio.paused);
	input_harness_wait_for(&audio.writes, 1, "resume feed");
	g_assert_cmpint(audio.vis_time, ==, 500);
	g_assert_cmpint(audio.vis_time, >, 100);
	g_assert_cmpuint(audio.vis->len, ==, audio.pcm->len);
	g_assert_cmpuint(audio.vis->len, >, 0);
	plugin->stop();
	input_harness_close();
	g_byte_array_unref(expected_pcm);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/ffaudio-playlist/good-unusual-good", test_good_unusual_good);
	g_test_add_func("/ffaudio-playlist/good-rejected-good", test_good_rejected_good);
	g_test_add_func("/ffaudio-playlist/all-invalid-terminates", test_all_invalid_terminates);
	g_test_add_func("/ffaudio-playlist/stuck-output-advances-once",
			test_stuck_output_advances_once);
	g_test_add_func("/ffaudio-playlist/aac-trailing", test_aac_trailing);
	g_test_add_func("/ffaudio-playlist/vis-feed-pause-decode-ahead",
			test_vis_feed_pause_and_decode_ahead);
	playlist_ffaudio_notify_register_tests();
	playlist_ffaudio_identity_register_tests();
	playlist_ffaudio_song_change_register_tests();
	playlist_ffaudio_eof_register_tests();
	return g_test_run();
}
