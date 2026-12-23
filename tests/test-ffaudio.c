#include <glib/gstdio.h>
#include <unistd.h>
#include "audio-fixture.h"
#include "playback-capture.h"
#include "test-ffaudio-fixture.h"

static void check_playback(guint channels)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-playback");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "seek-target");
	g_autofree gchar *path = ffaudio_fixture_encode_clip(
		ctx, 3 * 48000, channels, "tone.wav", NULL, &error);
	g_autofree gchar *title = NULL;
	int length;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_cmpstr(plugin->description, ==, "FFmpeg Audio Player");
	g_assert_nonnull(plugin->about);
	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, ==, 3000);

	input_harness_set_capacity(&audio, 0);
	input_harness_set_busy(&audio, TRUE);
	plugin->play_file(path);
	input_harness_wait_for(&audio.polls, 2, "backpressure");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	plugin->seek(2);
	plugin->seek(1);
	input_harness_wait_flush(&audio, 1000, "seek to one second");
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
			g_error("Output never reached the end of the track");
		g_usleep(1000);
	}
	gboolean draining = g_atomic_int_get(&audio.draining);

	g_assert_true(draining);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	input_harness_set_capacity(&audio, 0);
	g_atomic_int_set(&audio.polls, 0);
	plugin->seek(0);
	input_harness_wait_for(&audio.polls, 1, "restart after EOF");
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
	guint frames = audio.pcm->len / (2 * channels);
	g_assert_cmpuint(frames, >=, 48000 * 2);
	g_assert_cmpuint(frames, <, 48000 * 2 + 1024);
	const gint16 *samples = (const gint16 *)audio.pcm->data;
	int peak = 0;
	for (guint i = 0; i < frames; i++)
	{
		peak = MAX(peak, ABS(samples[i * channels]));
		if (channels == 2)
			g_assert_cmpint(samples[i * 2 + 1], ==, 0);
	}
	g_assert_cmpint(peak, >, 1000);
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

static void check_format(const char *codec)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-format");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, codec);
	const guint frames = 12000;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 2, 440.0);
	g_autofree gchar *options = g_strdup_printf("-ac 2 -c:a %s -f wav", codec);
	g_autofree gchar *path = audio_fixture_encode_custom(
		ctx, &spec, "format.wav", codec, options, ffaudio_fixture_tags,
		&error);
	g_assert_no_error(error);
	AudioFixtureDecoded decoded = { 0 };
	g_assert_true(audio_fixture_decode(ctx, path, &decoded, &error));
	g_assert_no_error(error);
	g_assert_cmpint(decoded.sample_rate, ==, 48000);
	g_assert_cmpint(decoded.channels, ==, 2);
	g_assert_cmpuint(decoded.frames, ==, frames);
	audio_fixture_decoded_clear(&decoded);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpint(audio.format, ==, FMT_S16_NE);
	g_assert_cmpint(audio.rate, ==, 48000);
	g_assert_cmpint(audio.channels, ==, 2);
	g_assert_cmpuint(audio.pcm->len / 4, >=, frames);
	const gint16 *samples = (const gint16 *)audio.pcm->data;
	int peak = 0;
	for (guint i = 0; i < audio.pcm->len / 2; i++)
		peak = MAX(peak, ABS(samples[i]));
	g_assert_cmpint(peak, >, 1000);
	input_harness_close();
}

static void test_formats(void)
{
	const char *codecs[] = {
		"pcm_u8", "pcm_s24le", "pcm_s32le", "pcm_f32le",
		"pcm_f64le", "pcm_alaw", "pcm_mulaw",
	};
	for (gsize i = 0; i < G_N_ELEMENTS(codecs); i++)
		check_format(codecs[i]);
}

static void test_wrong_extension(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-wrong-extension");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "wrong-extension");
	g_autofree gchar *path = ffaudio_fixture_encode_clip(
		ctx, 14928, 1, "misleading.mp3", NULL, &error);
	g_autofree gchar *title = NULL;
	int length;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, ==, 311);
	input_harness_close();
}

static guint64 bytes_read(void)
{
	g_autofree char *stats = NULL;
	guint64 bytes;

	if (!g_file_get_contents("/proc/self/io", &stats, NULL, NULL) ||
	    sscanf(stats, "rchar: %" G_GUINT64_FORMAT, &bytes) != 1)
		g_error("Cannot read rchar from /proc/self/io");
	return bytes;
}

static void test_bounded(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-bounded");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "bounded");
	const guint frames = 30 * 48000;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 2, 440.0);
	g_autofree gchar *path = audio_fixture_encode(
		ctx, &spec, AUDIO_FIXTURE_FORMAT_WAV_PCM_S16LE, "large.wav",
		ffaudio_fixture_tags, &error);
	g_assert_no_error(error);
	g_autofree gchar *title = NULL;
	int length;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	guint64 before = bytes_read();
	g_assert_true(plugin->is_our_file(path));
	g_assert_cmpuint(bytes_read() - before, <=, 192 * 1024);
	guint64 after = bytes_read();
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpuint(bytes_read() - after, <=, 192 * 1024);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, ==, 30000);
	input_harness_close();
}

static void test_output_error(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-output-error");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "output-error");
	g_autofree gchar *path = ffaudio_fixture_encode_clip(
		ctx, 14928, 1, "tone.wav", NULL, &error);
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
	g_assert_cmpuint(audio.vis->len, ==, 0);
	g_assert_cmpint(audio.closes, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	input_harness_close();
}

static void test_cancel(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-cancel");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "cancel");
	g_autofree gchar *path = ffaudio_fixture_encode_clip(
		ctx, 14928, 1, "tone.wav", NULL, &error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_set_capacity(&audio, 0);
	plugin->play_file(path);
	input_harness_wait_for(&audio.polls, 2, "full output buffer");
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(plugin->get_time(), ==, -1);

	g_atomic_int_set(&audio.polls, 0);
	plugin->play_file(path);
	input_harness_wait_for(&audio.polls, 1, "reopened output");
	plugin->pause(TRUE);
	plugin->cleanup();
	g_assert_cmpint(audio.opens, ==, 2);
	g_assert_cmpint(audio.closes, ==, 2);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	g_assert_cmpuint(audio.vis->len, ==, 0);
	input_harness_close();
	g_assert_cmpint(audio.closes, ==, 2);
}

static void test_drain_311ms_with_500ms_buffer(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-drain");
	GError *error = NULL;
	const guint frames = 14928;
	const gint buffer_bytes = 48000 * 2 * 500 / 1000;

	audio_fixture_begin_case(ctx, "drain-311ms");
	g_autofree gchar *path = ffaudio_fixture_encode_clip(
		ctx, frames, 1, "drain.wav", NULL, &error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	PlaybackCapture playback;

	playback_capture_install(&playback, plugin, &audio);
	playback_capture_start_drain_clock(&playback, buffer_bytes, 5);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(playback.drain_time_ms, >=, 311);
	g_assert_cmpuint(audio.pcm->len, ==, frames * 2);
	g_assert_cmpuint(audio.pcm->len, <=, buffer_bytes);
	plugin->stop();
	playback_capture_restore(&playback, plugin);
	input_harness_close();
}

static void wait_for_eof(InputPlugin *plugin, InputCapture *audio)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (!g_atomic_int_get(&audio->playing_calls))
	{
		g_assert_cmpint(plugin->get_time(), >=, 0);
		if (g_get_monotonic_time() >= deadline)
			g_error("Timed out waiting for decoder EOF");
		g_usleep(1000);
	}
}

static void test_stuck_output_eof(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-stuck-output");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "stuck-output");
	g_autofree gchar *first = ffaudio_fixture_encode_clip(
		ctx, 48000, 1, "first.wav", NULL, &error);
	g_assert_no_error(error);
	g_autofree gchar *second = ffaudio_fixture_encode_clip(
		ctx, 2 * 48000, 1, "second.wav", NULL, &error);
	g_assert_no_error(error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_set_busy(&audio, TRUE);
	plugin->play_file(first);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpuint(audio.pcm->len, >=, 48000 * 2);
	plugin->play_file(second);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 2);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpuint(audio.pcm->len, >=, 3 * 48000 * 2);
	plugin->stop();
	input_harness_close();
}

static void test_drain_controls(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-drain-controls");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "controls");
	g_autofree gchar *path = ffaudio_fixture_encode_clip(
		ctx, 3 * 48000, 1, "controls.wav", NULL, &error);
	g_assert_no_error(error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_set_busy(&audio, TRUE);
	input_harness_set_capacity(&audio, 1024 * 1024);
	input_harness_set_output_clock(&audio, 250);
	plugin->play_file(path);
	wait_for_eof(plugin, &audio);
	g_assert_cmpuint(audio.pcm->len, >=, 3 * 48000 * 2);
	g_assert_cmpint(plugin->output->written_time(), >, 250);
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
	g_assert_cmpint(plugin->get_time(), ==, 250);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	g_assert_cmpint(plugin->get_time(), ==, 250);
	plugin->pause(FALSE);
	g_assert_false(audio.paused);
	g_assert_cmpint(plugin->get_time(), ==, 250);

	input_harness_set_capacity(&audio, 0);
	g_atomic_int_set(&audio.playing_calls, 0);
	g_atomic_int_set(&audio.flushes, 0);
	plugin->seek(1);
	input_harness_wait_flush(&audio, 1000, "seek during drain");
	g_assert_cmpint(audio.flush_time, ==, 1000);
	g_assert_cmpint(plugin->get_time(), ==, 250);
	input_harness_set_capacity(&audio, 1024 * 1024);
	wait_for_eof(plugin, &audio);
	g_assert_cmpint(audio.flush_time, ==, 1000);
	g_assert_cmpint(plugin->get_time(), ==, 250);
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.closes, ==, 1);
	input_harness_close();
}

static void test_reject(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-reject");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "reject");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 14928, 1, 440.0);
	const char *options[] = {
		"-c:a aac -f mp4",
		"-c:a adpcm_ms -f wav",
		"-ac 6 -c:a pcm_s16le -f wav",
	};
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	for (gsize i = 0; i < G_N_ELEMENTS(options); i++)
	{
		g_autofree gchar *path = audio_fixture_encode_custom(
			ctx, &spec, "misleading.wav", NULL, options[i], NULL,
			&error);
		g_assert_no_error(error);
		ffaudio_fixture_reject(plugin, path);
	}
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), "broken.wav", NULL);
	gboolean written = g_file_set_contents(path,
		"RIFF\x24\x00\x00\x00WAVEfmt ", 16, NULL);
	g_assert_true(written);
	ffaudio_fixture_reject(plugin, path);
	const char *uri = "https://example.invalid/audio.wav";
	g_assert_false(plugin->is_our_file((char *)uri));
	g_assert_cmpint(audio.opens, ==, 0);
	g_assert_cmpint(audio.info_calls, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	input_harness_close();
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/ffaudio/mono", test_mono);
	g_test_add_func("/ffaudio/stereo", test_stereo);
	g_test_add_func("/ffaudio/formats", test_formats);
	g_test_add_func("/ffaudio/wrong-extension", test_wrong_extension);
	g_test_add_func("/ffaudio/bounded", test_bounded);
	g_test_add_func("/ffaudio/stuck-output-eof", test_stuck_output_eof);
	g_test_add_func("/ffaudio/drain-controls", test_drain_controls);
	g_test_add_func("/ffaudio/output-error", test_output_error);
	g_test_add_func("/ffaudio/cancel", test_cancel);
	g_test_add_func("/ffaudio/drain-311ms-500ms-buffer",
			test_drain_311ms_with_500ms_buffer);
	g_test_add_func("/ffaudio/reject", test_reject);
	ffaudio_register_edit_tests();
	return g_test_run();
}
