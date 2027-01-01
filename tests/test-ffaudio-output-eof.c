#include "test-ffaudio-fixture.h"

static void wait_for_playing(InputPlugin *plugin, InputCapture *audio)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (!g_atomic_int_get(&audio->playing_calls))
	{
		g_assert_cmpint(plugin->get_time(), >=, 0);
		if (g_get_monotonic_time() >= deadline)
			g_error("Timed out waiting for output EOF");
		g_usleep(1000);
	}
}

static void test_output_failure_after_eof(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-output-failure-eof");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "output-failure-eof");
	g_autofree gchar *path = ffaudio_fixture_encode_clip(
		ctx, 48000, 1, "failure-eof.wav", NULL, &error);
	g_assert_no_error(error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_set_busy(&audio, TRUE);
	input_harness_set_capacity(&audio, 1024 * 1024);
	input_harness_set_output_clock(&audio, 250);
	plugin->play_file(path);
	wait_for_playing(plugin, &audio);
	g_assert_cmpint(plugin->get_time(), ==, 250);
	g_atomic_int_set(&audio.output_failed, TRUE);
	input_harness_set_busy(&audio, FALSE);
	g_assert_cmpint(plugin->get_time(), ==, -2);
	g_assert_cmpint(plugin->get_time(), ==, -2);
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	input_harness_close();
}

/* A held or frozen position behind the written clock must not converge
   into EOF; exact convergence still finishes a stuck output and failure
   keeps precedence. */
static void test_frozen_tail_no_eof(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-frozen-tail-eof");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "frozen-tail-eof");
	g_autofree gchar *path = ffaudio_fixture_encode_clip(
		ctx, 48000, 1, "frozen-tail.wav", NULL, &error);
	g_assert_no_error(error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_set_busy(&audio, TRUE);
	input_harness_set_capacity(&audio, 1024 * 1024);
	input_harness_set_output_clock(&audio, 250);
	plugin->play_file(path);
	wait_for_playing(plugin, &audio);
	input_harness_set_output_clock(&audio, 1000);
	input_harness_set_written_clock(&audio, 1001);
	g_assert_cmpint(plugin->get_time(), ==, 1000);
	input_harness_set_written_clock(&audio, 1002);
	g_assert_cmpint(plugin->get_time(), ==, 1000);
	input_harness_set_output_clock(&audio, 1002);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	input_harness_set_output_clock(&audio, 1000);
	input_harness_set_written_clock(&audio, 1000);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_atomic_int_set(&audio.output_failed, TRUE);
	input_harness_set_busy(&audio, FALSE);
	g_assert_cmpint(plugin->get_time(), ==, -2);
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	input_harness_close();
}

/* Decoder EOF during a pause with retained device audio: no EOF while
   paused, and EOF only after the resumed drain genuinely completes. */
static void test_paused_drain_no_eof(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-paused-drain-eof");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "paused-drain-eof");
	g_autofree gchar *path = ffaudio_fixture_encode_clip(
		ctx, 48000, 1, "paused-drain.wav", NULL, &error);
	g_assert_no_error(error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_set_busy(&audio, TRUE);
	input_harness_set_capacity(&audio, 1024 * 1024);
	input_harness_set_output_clock(&audio, 250);
	plugin->play_file(path);
	wait_for_playing(plugin, &audio);
	input_harness_set_output_clock(&audio, 1000);
	input_harness_set_written_clock(&audio, 1001);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	g_assert_cmpint(plugin->get_time(), ==, 1000);
	g_assert_cmpint(plugin->get_time(), ==, 1000);
	plugin->pause(FALSE);
	g_assert_false(audio.paused);
	g_assert_cmpint(plugin->get_time(), ==, 1000);
	input_harness_set_busy(&audio, FALSE);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	input_harness_close();
}

void ffaudio_register_output_tests(void)
{
	g_test_add_func("/ffaudio/output-failure-after-eof",
			test_output_failure_after_eof);
	g_test_add_func("/ffaudio/frozen-tail-no-eof",
			test_frozen_tail_no_eof);
	g_test_add_func("/ffaudio/paused-drain-no-eof",
			test_paused_drain_no_eof);
}
