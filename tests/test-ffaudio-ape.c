#include <glib/gstdio.h>
#include "audio-fixture.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"

static gchar *make_ape(AudioFixtureContext *ctx, const char *name,
		       guint frames, guint channels, gboolean tagged)
{
	GByteArray *bytes = ffaudio_fixture_build_ape(frames, channels, 3990, 16);

	g_assert_nonnull(bytes);
	if (tagged)
		ffaudio_fixture_append_ape_tag(bytes);
	g_autofree gchar *path = g_build_filename(audio_fixture_case_dir(ctx),
						  name, NULL);

	gboolean written = g_file_set_contents(path, (const gchar *) bytes->data,
					      bytes->len, NULL);

	g_assert_true(written);
	g_byte_array_unref(bytes);
	return g_strdup(path);
}

static void check_playback(guint channels)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-ape-playback");
	const guint frames = 3 * 48000;

	audio_fixture_begin_case(ctx, channels == 1 ? "mono" : "stereo");
	g_autofree gchar *path = make_ape(ctx, channels == 1 ? "mono.ape" :
					 "stereo.ape", frames, channels, TRUE);
	g_autofree gchar *title = NULL;
	int length = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, ==, 3000);

	input_harness_set_capacity(&audio, 0);
	input_harness_set_busy(&audio, TRUE);
	plugin->play_file(path);
	input_harness_wait_for(&audio.polls, 2, "APE backpressure");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	plugin->seek(2);
	plugin->seek(1);
	input_harness_wait_flush(&audio, 1000, "APE seek to one second");
	g_assert_cmpint(plugin->get_time(), ==, 1000);
	input_harness_set_capacity(&audio, 513);
	plugin->pause(FALSE);
	g_assert_false(audio.paused);
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (!g_atomic_int_get(&audio.draining))
	{
		int time = plugin->get_time();

		if (time < 0)
			break;
		g_assert_cmpint(time, >=, 1000);
		if (g_get_monotonic_time() >= deadline)
			g_error("APE output never reached the end of the track");
		g_usleep(1000);
	}
	gboolean draining = g_atomic_int_get(&audio.draining);

	g_assert_true(draining);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	input_harness_set_capacity(&audio, 0);
	g_atomic_int_set(&audio.polls, 0);
	plugin->seek(0);
	input_harness_wait_for(&audio.polls, 1, "APE restart after EOF");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->stop();
	plugin->stop();

	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_true(audio.opened_on_caller);
	g_assert_true(audio.informed_on_caller);
	g_assert_cmpint(audio.info_calls, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.format, ==, FMT_S16_NE);
	g_assert_cmpint(audio.rate, ==, 48000);
	g_assert_cmpint(audio.channels, ==, channels);
	g_assert_cmpstr(audio.title, ==, title);
	g_assert_cmpint(audio.length, ==, length);
	g_assert_cmpint(audio.frequency, ==, audio.rate);
	g_assert_cmpint(audio.info_channels, ==, audio.channels);
	g_assert_cmpint(audio.bitrate, >, 0);
	g_assert_cmpint(audio.flush_time, ==, 0);
	g_assert_cmpuint(audio.pcm->len / (2 * channels), >=, 48000 * 2);
	g_assert_cmpuint(audio.pcm->len / (2 * channels), <,
			 48000 * 2 + 1024);
	for (gsize i = 0; i < audio.pcm->len; i++)
		g_assert_cmpint(audio.pcm->data[i], ==, 0);
	g_assert_cmpmem(audio.vis->data, audio.vis->len,
			audio.pcm->data, audio.pcm->len);
	g_assert_cmpint(audio.vis_time, >, 2900);
	input_harness_close();
}

static void test_mono(void)
{
	check_playback(1);
}

static void test_stereo(void)
{
	check_playback(2);
}

static void test_title_fallback(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-ape-fallback");
	audio_fixture_begin_case(ctx, "fallback");
	g_autofree gchar *path = make_ape(ctx, "plain.ape", 14928, 1, FALSE);
	g_autofree gchar *title = NULL;
	int length = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "plain.ape");
	g_assert_cmpint(length, ==, 311);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpstr(audio.title, ==, "plain.ape");
	g_assert_cmpint(audio.length, ==, 311);
	g_assert_cmpint(audio.bitrate, >, 0);
	g_assert_cmpint(audio.frequency, ==, 48000);
	g_assert_cmpint(audio.info_channels, ==, 1);
	g_assert_cmpuint(audio.pcm->len, ==, 14928 * 2);
	input_harness_close();
}

static void test_drain(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-ape-drain");
	const guint frames = 14928;
	const gint buffer_bytes = 48000 * 2 * 500 / 1000;

	audio_fixture_begin_case(ctx, "drain");
	g_autofree gchar *path = make_ape(ctx, "drain.ape", frames, 1, TRUE);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_start_drain_clock(&audio, buffer_bytes, 5);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.drain_time_ms, >=, 311);
	g_assert_cmpuint(audio.pcm->len, ==, frames * 2);
	g_assert_cmpuint(audio.pcm->len, <=, buffer_bytes);
	plugin->stop();
	input_harness_close();
}

static void test_output_error(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-ape-output-error");
	audio_fixture_begin_case(ctx, "output-error");
	g_autofree gchar *path = make_ape(ctx, "error.ape", 14928, 1, TRUE);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	audio.fail_open = TRUE;
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -2);
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.info_calls, ==, 0);
	g_assert_cmpint(audio.closes, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	g_assert_cmpuint(audio.vis->len, ==, 0);
	input_harness_close();
}

static void test_controls(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-ape-controls");
	audio_fixture_begin_case(ctx, "controls");
	g_autofree gchar *path = make_ape(ctx, "controls.ape", 3 * 48000, 1,
					  TRUE);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_set_busy(&audio, TRUE);
	input_harness_set_capacity(&audio, 1024 * 1024);
	input_harness_set_output_clock(&audio, 250);
	plugin->play_file(path);
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (!g_atomic_int_get(&audio.playing_calls))
	{
		g_assert_cmpint(plugin->get_time(), >=, 0);
		if (g_get_monotonic_time() >= deadline)
			g_error("Timed out waiting for APE decoder EOF");
		g_usleep(1000);
	}
	g_assert_cmpint(plugin->get_time(), ==, 250);
	input_harness_set_output_clock(&audio, 0);
	g_assert_cmpint(plugin->get_time(), ==, 0);
	input_harness_set_output_clock(&audio, 500);
	input_harness_set_written_clock(&audio, 0);
	g_assert_cmpint(plugin->get_time(), ==, 500);
	input_harness_set_written_clock(&audio, -1);
	input_harness_set_output_clock(&audio, plugin->output->written_time());
	g_assert_cmpint(plugin->get_time(), ==, -1);
	input_harness_set_output_clock(&audio, 250);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	g_assert_cmpint(plugin->get_time(), ==, 250);
	plugin->pause(FALSE);
	g_assert_false(audio.paused);
	g_assert_cmpint(plugin->get_time(), ==, 250);
	input_harness_set_capacity(&audio, 0);
	input_harness_set_output_clock(&audio, 250);
	g_atomic_int_set(&audio.playing_calls, 0);
	g_atomic_int_set(&audio.flushes, 0);
	plugin->seek(1);
	input_harness_wait_flush(&audio, 1000, "APE seek during drain");
	g_assert_cmpint(audio.flush_time, ==, 1000);
	input_harness_set_capacity(&audio, 1024 * 1024);
	g_atomic_int_set(&audio.playing_calls, 0);
	deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	while (!g_atomic_int_get(&audio.playing_calls))
	{
		g_assert_cmpint(plugin->get_time(), >=, 0);
		if (g_get_monotonic_time() >= deadline)
			g_error("Timed out waiting for APE seek drain");
		g_usleep(1000);
	}
	g_assert_cmpint(audio.flush_time, ==, 1000);
	g_assert_cmpint(plugin->get_time(), ==, 250);
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.closes, ==, 1);
	input_harness_close();
}


static void test_local_only(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-ape-local-only");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "local-only");
	g_autofree gchar *bad = g_build_filename(audio_fixture_case_dir(ctx),
						 "bad.ape", NULL);

	gboolean written = g_file_set_contents(bad, "MAC \xff\xff\xff\xff", 8,
					      NULL);

	g_assert_true(written);
	g_autofree gchar *unrelated = g_build_filename(
		audio_fixture_case_dir(ctx), "notes.txt", NULL);

	written = g_file_set_contents(unrelated, "not audio\n", 10, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	const char *uri = "https://example.invalid/song.ape";
	gchar *title = NULL;
	int length = 0;

	g_assert_true(plugin->is_our_file((char *) uri));
	plugin->get_song_info((char *) uri, &title, &length);
	g_assert_nonnull(title);
	g_assert_cmpint(length, ==, -1);
	g_free(title);
	ffaudio_fixture_reject(plugin, (char *) "file:///example.invalid/song.ape");
	ffaudio_fixture_reject(plugin, bad);
	ffaudio_fixture_reject(plugin, unrelated);
	g_assert_cmpint(audio.opens, ==, 0);
	g_assert_cmpint(audio.info_calls, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	input_harness_close();
}

void ffaudio_register_ape_tests(void)
{
	g_test_add_func("/ffaudio/ape/mono", test_mono);
	g_test_add_func("/ffaudio/ape/stereo", test_stereo);
	g_test_add_func("/ffaudio/ape/title-fallback", test_title_fallback);
	g_test_add_func("/ffaudio/ape/drain", test_drain);
	g_test_add_func("/ffaudio/ape/output-error", test_output_error);
	g_test_add_func("/ffaudio/ape/controls", test_controls);
	g_test_add_func("/ffaudio/ape/local-only", test_local_only);
}
