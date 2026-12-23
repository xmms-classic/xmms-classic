#include <glib/gstdio.h>
#include <unistd.h>
#include "audio-fixture.h"
#include "input-harness.h"
#include "playback-capture.h"
#include "test-aac-fixture.h"

static void check_playback(AudioFixtureFormat format, int channels)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("aac-playback");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "seek-target");
	g_autofree gchar *path = aac_fixture_encode_clip(ctx, 3 * 48000, channels, format,
					     "tone.m4a", NULL, &error);
	g_autofree gchar *title = NULL;
	int length;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

	g_assert_cmpstr(plugin->description, ==, "AAC/MP4 Audio Player");
	g_assert_nonnull(plugin->about);
	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, ==, 3000);

	input_harness_set_capacity(&audio, 0);
	input_harness_set_busy(&audio, TRUE);
	input_harness_set_lag(&audio, 2);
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
		g_assert_cmpint(plugin->get_time(), >=, 1000);
		if (g_get_monotonic_time() >= deadline)
			g_error("Output never reached the end of the track");
		g_usleep(1000);
	}
	g_assert_cmpint(plugin->get_time(), >=, length - 10);
	input_harness_set_busy(&audio, FALSE);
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

static void test_playback(void)
{
	check_playback(AUDIO_FIXTURE_FORMAT_M4A_AAC, 1);
}

static void test_alac(void)
{
	check_playback(AUDIO_FIXTURE_FORMAT_M4A_ALAC, 2);
}

static void test_output_error(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("aac-output-error");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "output-error");
	g_autofree gchar *path = aac_fixture_encode_clip(ctx, 14928, 1,
					     AUDIO_FIXTURE_FORMAT_M4A_AAC,
					     "tone.m4a", NULL, &error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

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
	g_autoptr(AudioFixtureContext) ctx = audio_fixture_context_new("aac-cancel");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "cancel");
	g_autofree gchar *path = aac_fixture_encode_clip(ctx, 14928, 1,
					     AUDIO_FIXTURE_FORMAT_M4A_AAC,
					     "tone.m4a", NULL, &error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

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

static int stuck_buffer_playing(void)
{
	return TRUE;
}

static void test_eof_with_stuck_output(void)
{
	g_autoptr(AudioFixtureContext) ctx = audio_fixture_context_new("aac-stuck");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "stuck");
	g_autofree gchar *path = aac_fixture_encode_clip(ctx, 14928, 1,
					     AUDIO_FIXTURE_FORMAT_M4A_AAC,
					     "stuck.m4a", NULL, &error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);
	int (*buffer_playing)(void) = plugin->output->buffer_playing;

	plugin->output->buffer_playing = stuck_buffer_playing;
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	plugin->output->buffer_playing = buffer_playing;
	g_assert_cmpuint(audio.pcm->len, >=, 14928 * 2);
	input_harness_close();
}

static void test_drain_311ms_with_500ms_buffer(void)
{
	g_autoptr(AudioFixtureContext) ctx = audio_fixture_context_new("aac-drain");
	GError *error = NULL;
	const guint frames = 14928;
	const gint buffer_bytes = 48000 * 2 * 500 / 1000;

	audio_fixture_begin_case(ctx, "drain-311ms");
	g_autofree gchar *path = aac_fixture_encode_clip(ctx, frames, 1,
					     AUDIO_FIXTURE_FORMAT_M4A_AAC,
					     "drain.m4a", NULL, &error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);
	PlaybackCapture playback;

	playback_capture_install(&playback, plugin, &audio);
	playback_capture_start_drain_clock(&playback, buffer_bytes, 5);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(playback.drain_time_ms, >=, 311);
	g_assert_cmpuint(audio.pcm->len, >, 0);
	g_assert_cmpuint(audio.pcm->len, <=, buffer_bytes);
	g_assert_cmpuint(audio.pcm->len / 2, >=, frames);
	plugin->stop();
	playback_capture_restore(&playback, plugin);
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

static void test_adts(void)
{
	g_autoptr(AudioFixtureContext) ctx = audio_fixture_context_new("aac-adts");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "adts");
	const guint frames = 14928;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);
	g_autofree gchar *path = audio_fixture_encode(
		ctx, &spec, AUDIO_FIXTURE_FORMAT_ADTS_AAC, "tone.aac",
		"-write_id3v2 1 -metadata artist=Trio -metadata title=Rain",
		&error);
	g_assert_no_error(error);
	g_assert_true(audio_fixture_verify_clean(ctx, &spec, path, FALSE,
						 &error));
	g_assert_no_error(error);
	g_autofree gchar *plain = audio_fixture_encode(
		ctx, &spec, AUDIO_FIXTURE_FORMAT_ADTS_AAC, "plain.aac", NULL,
		&error);
	g_assert_no_error(error);
	g_assert_true(audio_fixture_verify_clean(ctx, &spec, plain, FALSE,
						 &error));
	g_assert_no_error(error);
	g_autofree char *raw_frames = NULL;
	g_autofree char *title = NULL;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);
	int length;
	gsize size;

	plugin->get_song_info(plain, &title, &length);
	g_assert_cmpstr(title, ==, "plain.aac");
	g_assert_cmpint(length, ==, -1);
	g_clear_pointer(&title, g_free);
	if (!g_file_get_contents(plain, &raw_frames, &size, NULL))
		g_error("Cannot read ADTS frames from %s", plain);
	FILE *file = g_fopen(path, "ab");
	g_assert_nonnull(file);
	g_assert_cmpuint(size, >, 0);
	for (gsize i = 0; i < 8 * 1024 * 1024; i += size)
	{
		gsize written = fwrite(raw_frames, 1, size, file);
		g_assert_cmpuint(written, ==, size);
	}
	if (fclose(file) != 0)
		g_error("Cannot finish writing %s", path);

	guint64 before = bytes_read();
	g_assert_true(plugin->is_our_file(path));
	guint64 after = bytes_read();
	g_assert_cmpuint(after - before, <=, 132 * 1024);
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpuint(bytes_read() - after, <=, 132 * 1024);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, ==, -1);

	plugin->play_file(plain);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpstr(audio.title, ==, "plain.aac");
	g_assert_cmpint(audio.length, ==, -1);
	g_assert_cmpint(audio.bitrate, ==, -1);
	g_assert_cmpuint(audio.pcm->len, >=, frames * 2);
	input_harness_close();
}

static void test_reject(gconstpointer options)
{
	g_autoptr(AudioFixtureContext) ctx = audio_fixture_context_new("aac-reject");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "reject");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 14928, 1, 440.0);
	g_autofree gchar *path = audio_fixture_encode_custom(
		ctx, &spec, "misleading.m4a", NULL, options, NULL, &error);
	g_assert_no_error(error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

	aac_fixture_reject(plugin, path);
	g_assert_cmpint(audio.opens, ==, 0);
	g_assert_cmpint(audio.info_calls, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	input_harness_close();
}

static void test_malformed(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("aac-malformed");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "malformed");
	g_autofree gchar *path = aac_fixture_encode_clip(ctx, 14928, 1,
					     AUDIO_FIXTURE_FORMAT_M4A_AAC,
					     "broken.m4a", NULL, &error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

	if (truncate(path, 128) != 0)
		g_error("Cannot truncate %s", path);
	aac_fixture_reject(plugin, path);
	if (!g_file_set_contents(path, "\xff\xf1\x50\x80\x01\x7f\xfcxxx", 10, NULL))
		g_error("Cannot write malformed ADTS fixture to %s", path);
	aac_fixture_reject(plugin, path);
	g_assert_cmpint(audio.opens, ==, 0);
	g_assert_cmpint(audio.info_calls, ==, 0);
	input_harness_close();
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/aac/playback", test_playback);
	g_test_add_func("/aac/alac", test_alac);
	g_test_add_func("/aac/output-error", test_output_error);
	g_test_add_func("/aac/cancel", test_cancel);
	g_test_add_func("/aac/eof-with-stuck-output", test_eof_with_stuck_output);
	g_test_add_func("/aac/drain-311ms-500ms-buffer",
			test_drain_311ms_with_500ms_buffer);
	g_test_add_func("/aac/adts", test_adts);
	g_test_add_func("/aac/reject/malformed", test_malformed);
	g_test_add_data_func("/aac/reject/video",
			     "-f lavfi -i color=s=16x16:d=0.5 -c:v mpeg4 -c:a aac -f mp4",
			     test_reject);
	g_test_add_data_func("/aac/reject/drm",
			     "-c:a aac -encryption_scheme cenc-aes-ctr "
			     "-encryption_key 00112233445566778899aabbccddeeff "
			     "-encryption_kid 00112233445566778899aabbccddeeff -f mp4",
			     test_reject);
	g_test_add_data_func("/aac/reject/codec", "-c:a ac3 -f mp4", test_reject);
	g_test_add_data_func("/aac/reject/container",
			     "-c:a aac -f matroska", test_reject);
	g_test_add_data_func("/aac/reject/multichannel",
			     "-ac 6 -c:a aac -f mp4", test_reject);
	g_test_add_data_func("/aac/reject/multichannel-adts",
			     "-ac 6 -c:a aac -f adts", test_reject);
	aac_register_edit_tests();
	return g_test_run();
}
