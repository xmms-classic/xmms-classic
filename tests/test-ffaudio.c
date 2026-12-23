#include <glib/gstdio.h>
#include <unistd.h>
#include "input-harness.h"

static gint capacity, polls, flushed;
static gboolean draining;
static OutputPlugin original;
static InputCapture *capture;

static char *make_wav(const char *name, int seconds, const char *options,
		      gboolean tags)
{
	gchar *path = g_build_filename(g_get_home_dir(), name, NULL);
	g_autofree char *quoted = g_shell_quote(path);
	g_autofree char *meta = tags ? g_strdup_printf(
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata album=Weather -metadata track=3 "
		"-metadata date=2025") : g_strdup("");
	g_autofree char *command = g_strdup_printf(
		"ffmpeg -nostdin -loglevel error -y -f lavfi -i "
		"sine=r=48000:d=%d %s %s %s", seconds, options, meta, quoted);
	GError *error = NULL;
	int status;

	if (g_mkdir_with_parents(g_get_home_dir(), 0700) != 0)
		g_error("Cannot create fixture directory: %s", g_get_home_dir());
	g_spawn_command_line_sync(command, NULL, NULL, &status, &error);
	g_assert_no_error(error);
	g_spawn_check_wait_status(status, &error);
	g_assert_no_error(error);
	return path;
}

static void wait_for(gint *value, int target, const char *event)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (g_atomic_int_get(value) < target)
	{
		if (g_get_monotonic_time() >= deadline)
			g_error("Timed out waiting for %s", event);
		g_usleep(1000);
	}
}

static int buffer_playing(void)
{
	draining = TRUE;
	return TRUE;
}

static int buffer_free(void)
{
	g_atomic_int_inc(&polls);
	return g_atomic_int_get(&capacity);
}

static void check_write(void *data, int size)
{
	int available = g_atomic_int_get(&capacity);

	g_assert_cmpint(size, <=, available);
	g_assert_false(capture->paused);
	g_assert_cmpint(size % (2 * capture->channels), ==, 0);
	g_assert_cmpuint(capture->vis->len, ==, capture->pcm->len + size);
	g_assert_cmpint(capture->vis_time, ==, original.written_time());
	original.write_audio(data, size);
}

static void capture_flush(int time)
{
	original.flush(time);
	g_atomic_int_set(&flushed, time == 1000);
}

static void check_playback(const char *options, int channels)
{
	g_autofree char *path = make_wav("tone.wav", 3, options, TRUE);
	g_autofree char *title = NULL;
	int length;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_cmpstr(plugin->description, ==, "FFmpeg Audio Player");
	g_assert_nonnull(plugin->about);
	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, ==, 3000);

	capture = &audio;
	capacity = polls = flushed = 0;
	draining = FALSE;
	original = *plugin->output;
	plugin->output->buffer_playing = buffer_playing;
	plugin->output->buffer_free = buffer_free;
	plugin->output->write_audio = check_write;
	plugin->output->flush = capture_flush;
	plugin->play_file(path);
	wait_for(&polls, 2, "backpressure");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	plugin->seek(2);
	plugin->seek(1);
	wait_for(&flushed, TRUE, "seek to one second");
	g_assert_cmpint(plugin->get_time(), ==, 1000);
	g_atomic_int_set(&capacity, 513);
	plugin->pause(FALSE);
	g_assert_false(audio.paused);
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	while (!draining)
	{
		int time = plugin->get_time();

		if (time < 0)
			break;
		g_assert_cmpint(time, >=, 1000);
		if (g_get_monotonic_time() >= deadline)
			g_error("Output never reached the end of the track");
		g_usleep(1000);
	}
	g_assert_true(draining);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_atomic_int_set(&capacity, 0);
	g_atomic_int_set(&polls, 0);
	plugin->seek(0);
	wait_for(&polls, 1, "restart after EOF");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->stop();
	plugin->stop();
	*plugin->output = original;
	capture = NULL;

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
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_mono(void)
{
	check_playback("-ac 1 -c:a pcm_s16le -f wav", 1);
}

static void test_stereo(void)
{
	check_playback("-af 'pan=stereo|c0=c0|c1=0*c0' -ac 2 "
		       "-c:a pcm_s16le -f wav", 2);
}

static void check_format(const char *codec)
{
	g_autofree char *options = g_strdup_printf("-ac 2 -c:a %s -f wav",
						   codec);
	g_autofree char *path = make_wav("format.wav", 1, options, TRUE);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpint(audio.format, ==, FMT_S16_NE);
	g_assert_cmpint(audio.rate, ==, 48000);
	g_assert_cmpint(audio.channels, ==, 2);
	g_assert_cmpuint(audio.pcm->len / 4, >=, 48000);
	const gint16 *samples = (const gint16 *)audio.pcm->data;
	int peak = 0;
	for (guint i = 0; i < audio.pcm->len / 2; i++)
		peak = MAX(peak, ABS(samples[i]));
	g_assert_cmpint(peak, >, 1000);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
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
	g_autofree char *path = make_wav("misleading.mp3", 1,
					 "-ac 1 -c:a pcm_s16le -f wav", FALSE);
	g_autofree char *title = NULL;
	int length;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "misleading.mp3");
	g_assert_cmpint(length, ==, 1000);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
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
	g_autofree char *path = make_wav("large.wav", 30,
					 "-ac 2 -c:a pcm_s16le -f wav", TRUE);
	g_autofree char *title = NULL;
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
	g_assert_cmpint(g_remove(path), ==, 0);
}

static int stuck_buffer_playing(void)
{
	return TRUE;
}

static gint eof_calls;
static int clock_ms;

static int drain_buffer_playing(void)
{
	g_atomic_int_inc(&eof_calls);
	return TRUE;
}

static int fixed_output_time(void)
{
	return clock_ms;
}

static int zero_written_time(void)
{
	return 0;
}

static void wait_for_eof(InputPlugin *plugin)
{
	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;

	while (!g_atomic_int_get(&eof_calls))
	{
		g_assert_cmpint(plugin->get_time(), >=, 0);
		if (g_get_monotonic_time() >= deadline)
			g_error("Timed out waiting for decoder EOF");
		g_usleep(1000);
	}
}

static void test_stuck_output_eof(void)
{
	g_autofree char *first = make_wav("first.wav", 1,
					  "-ac 1 -c:a pcm_s16le -f wav", FALSE);
	g_autofree char *second = make_wav("second.wav", 2,
					   "-ac 1 -c:a pcm_s16le -f wav", FALSE);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	original = *plugin->output;
	plugin->output->buffer_playing = stuck_buffer_playing;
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
	*plugin->output = original;
	input_harness_close();
	g_assert_cmpint(g_remove(first), ==, 0);
	g_assert_cmpint(g_remove(second), ==, 0);
}

static void test_drain_controls(void)
{
	g_autofree char *path = make_wav("controls.wav", 3,
					 "-ac 1 -c:a pcm_s16le -f wav", FALSE);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	original = *plugin->output;
	eof_calls = polls = flushed = 0;
	clock_ms = 250;
	capacity = 1024 * 1024;
	plugin->output->buffer_playing = drain_buffer_playing;
	plugin->output->output_time = fixed_output_time;
	plugin->output->buffer_free = buffer_free;
	plugin->output->flush = capture_flush;
	plugin->play_file(path);
	wait_for_eof(plugin);
	g_assert_cmpuint(audio.pcm->len, >=, 3 * 48000 * 2);
	g_assert_cmpint(original.written_time(), >, clock_ms);
	g_assert_cmpint(plugin->get_time(), ==, 250);
	clock_ms = 0;
	g_assert_cmpint(plugin->get_time(), ==, 0);
	clock_ms = 500;
	plugin->output->written_time = zero_written_time;
	g_assert_cmpint(plugin->get_time(), ==, 500);
	plugin->output->written_time = original.written_time;
	clock_ms = original.written_time();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	clock_ms = 250;
	g_assert_cmpint(plugin->get_time(), ==, 250);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	g_assert_cmpint(plugin->get_time(), ==, 250);
	plugin->pause(FALSE);
	g_assert_false(audio.paused);
	g_assert_cmpint(plugin->get_time(), ==, 250);

	capacity = 0;
	g_atomic_int_set(&eof_calls, 0);
	g_atomic_int_set(&flushed, 0);
	plugin->seek(1);
	wait_for(&flushed, TRUE, "seek during drain");
	g_assert_cmpint(audio.flush_time, ==, 1000);
	g_assert_cmpint(plugin->get_time(), ==, 250);
	capacity = 1024 * 1024;
	wait_for_eof(plugin);
	g_assert_cmpint(audio.flush_time, ==, 1000);
	g_assert_cmpint(plugin->get_time(), ==, 250);
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.closes, ==, 1);
	*plugin->output = original;
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_output_error(void)
{
	g_autofree char *path = make_wav("tone.wav", 3,
					 "-ac 1 -c:a pcm_s16le -f wav", TRUE);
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
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_cancel(void)
{
	g_autofree char *path = make_wav("tone.wav", 3,
					 "-ac 1 -c:a pcm_s16le -f wav", TRUE);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	original = *plugin->output;
	plugin->output->buffer_free = buffer_free;
	capacity = polls = 0;
	plugin->play_file(path);
	wait_for(&polls, 2, "full output buffer");
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(plugin->get_time(), ==, -1);

	polls = 0;
	plugin->play_file(path);
	wait_for(&polls, 1, "reopened output");
	plugin->pause(TRUE);
	plugin->cleanup();
	g_assert_cmpint(audio.opens, ==, 2);
	g_assert_cmpint(audio.closes, ==, 2);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	g_assert_cmpuint(audio.vis->len, ==, 0);
	*plugin->output = original;
	input_harness_close();
	g_assert_cmpint(audio.closes, ==, 2);
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void reject(InputPlugin *plugin, char *path)
{
	char *title = path;
	int length = 0;

	g_assert_false(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_null(title);
	g_assert_cmpint(length, ==, -1);
	plugin->play_file(path);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	plugin->stop();
}

static void test_reject(void)
{
	const char *options[] = {
		"-c:a aac -f mp4",
		"-c:a adpcm_ms -f wav",
		"-ac 6 -c:a pcm_s16le -f wav",
	};
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	for (gsize i = 0; i < G_N_ELEMENTS(options); i++)
	{
		g_autofree char *path = make_wav("misleading.wav", 1,
						 options[i], FALSE);
		reject(plugin, path);
		g_assert_cmpint(g_remove(path), ==, 0);
	}
	g_autofree char *path = g_build_filename(g_get_home_dir(),
						 "broken.wav", NULL);
	gboolean written = g_file_set_contents(path,
		"RIFF\x24\x00\x00\x00WAVEfmt ", 16, NULL);
	g_assert_true(written);
	reject(plugin, path);
	g_assert_cmpint(g_remove(path), ==, 0);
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
	g_test_add_func("/ffaudio/reject", test_reject);
	return g_test_run();
}
