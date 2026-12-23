#include <glib/gstdio.h>
#include <unistd.h>
#include "input-harness.h"

static gint capacity, polls, flushed;
static gboolean draining;
static OutputPlugin original;
static InputCapture *capture;

static char *make_fixture(const char *name, const char *options)
{
	gchar *path = g_build_filename(g_get_home_dir(), name, NULL);
	g_autofree char *quoted = g_shell_quote(path);
	g_autofree char *command = g_strdup_printf(
		"ffmpeg -nostdin -loglevel error -f lavfi -i sine=r=48000:d=3 "
		"%s -metadata artist=Trio -metadata title=Rain %s", options, quoted);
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

static int delayed_output_time(void)
{
	int time = original.output_time();

	return draining ? MAX(time - 2, 0) : time;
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
	g_autofree char *path = make_fixture("tone.m4a", options);
	g_autofree char *title = NULL;
	int length;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

	g_assert_cmpstr(plugin->description, ==, "AAC/MP4 Audio Player");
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
	plugin->output->output_time = delayed_output_time;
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
		g_assert_cmpint(plugin->get_time(), >=, 1000);
		if (g_get_monotonic_time() >= deadline)
			g_error("Output never reached the end of the track");
		g_usleep(1000);
	}
	g_assert_cmpint(plugin->get_time(), >=, length - 10);
	plugin->output->buffer_playing = original.buffer_playing;
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	draining = FALSE;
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
	g_assert_cmpmem(audio.vis->data, audio.vis->len, audio.pcm->data, audio.pcm->len);
	g_assert_cmpint(audio.vis_time, >, 2900);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_playback(void)
{
	check_playback("-c:a aac", 1);
}

static void test_alac(void)
{
	check_playback("-af 'pan=stereo|c0=c0|c1=0*c0' -c:a alac", 2);
}

static void test_output_error(void)
{
	g_autofree char *path = make_fixture("tone.m4a", "-c:a aac");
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
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_cancel(void)
{
	g_autofree char *path = make_fixture("tone.m4a", "-c:a aac");
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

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

static void test_mp4(void)
{
	g_autofree char *path = make_fixture("audio.mp4", "-c:a aac");
	g_autofree char *renamed = g_build_filename(g_get_home_dir(), "audio.wav", NULL);
	g_autofree char *title = NULL;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);
	int length;

	g_assert_true(plugin->is_our_file(path));
	g_assert_cmpint(g_rename(path, renamed), ==, 0);
	g_assert_true(plugin->is_our_file(renamed));
	input_harness_set_format("%t by %p");
	plugin->get_song_info(renamed, &title, &length);
	g_assert_cmpstr(title, ==, "Rain by Trio");
	g_assert_cmpint(length, ==, 3000);
	plugin->play_file(renamed);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpstr(audio.title, ==, title);
	g_assert_cmpuint(audio.pcm->len, >=, 3 * 48000 * 2);
	input_harness_set_format(NULL);
	input_harness_close();
	g_assert_cmpint(g_remove(renamed), ==, 0);
}

static int stuck_buffer_playing(void)
{
	return TRUE;
}

static void test_eof_with_stuck_output(void)
{
	g_autofree char *path = make_fixture("stuck.m4a", "-c:a aac");
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);
	int (*buffer_playing)(void) = plugin->output->buffer_playing;

	plugin->output->buffer_playing = stuck_buffer_playing;
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	plugin->output->buffer_playing = buffer_playing;
	g_assert_cmpuint(audio.pcm->len, >=, 3 * 48000 * 2);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_mp4_trailing_data(void)
{
	g_autofree char *path = make_fixture("trailing.m4a", "-c:a aac");
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);
	guint8 junk[4096];

	memset(junk, 0xaa, sizeof junk);
	FILE *file = g_fopen(path, "ab");
	g_assert_nonnull(file);
	size_t written = fwrite(junk, 1, sizeof junk, file);
	g_assert_cmpuint(written, ==, sizeof junk);
	if (fclose(file) != 0)
		g_error("Cannot finish writing %s", path);

	g_assert_true(plugin->is_our_file(path));
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpuint(audio.pcm->len, >=, 3 * 48000 * 2);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

/* Linux rchar counts reads even when the fixture is in the page cache. */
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
	g_autofree char *path = make_fixture("tone.aac", "-c:a aac -write_id3v2 1 -f adts");
	g_autofree char *plain = make_fixture("plain.aac", "-c:a aac -f adts");
	g_autofree char *frames = NULL;
	g_autofree char *title = NULL;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);
	int length;
	gsize size;

	plugin->get_song_info(plain, &title, &length);
	g_assert_cmpstr(title, ==, "plain.aac");
	g_assert_cmpint(length, ==, -1);
	g_clear_pointer(&title, g_free);
	if (!g_file_get_contents(plain, &frames, &size, NULL))
		g_error("Cannot read ADTS frames from %s", plain);
	FILE *file = g_fopen(path, "ab");
	g_assert_nonnull(file);
	g_assert_cmpuint(size, >, 0);
	for (gsize i = 0; i < 8 * 1024 * 1024; i += size)
	{
		gsize written = fwrite(frames, 1, size, file);
		g_assert_cmpuint(written, ==, size);
	}
	if (fclose(file) != 0)
		g_error("Cannot finish writing %s", path);

	/* Allow for the counter read and file header beyond the 128 KiB probe. */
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
	g_assert_cmpuint(audio.pcm->len, >=, 3 * 48000 * 2);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
	g_assert_cmpint(g_remove(plain), ==, 0);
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

static void test_reject(gconstpointer options)
{
	g_autofree char *path = make_fixture("misleading.m4a", options);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

	reject(plugin, path);
	g_assert_cmpint(audio.opens, ==, 0);
	g_assert_cmpint(audio.info_calls, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_malformed(void)
{
	g_autofree char *path = make_fixture("broken.m4a", "-c:a aac");
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

	if (truncate(path, 128) != 0)
		g_error("Cannot truncate %s", path);
	reject(plugin, path);
	if (!g_file_set_contents(path, "\xff\xf1\x50\x80\x01\x7f\xfcxxx", 10, NULL))
		g_error("Cannot write malformed ADTS fixture to %s", path);
	reject(plugin, path);
	g_assert_cmpint(audio.opens, ==, 0);
	g_assert_cmpint(audio.info_calls, ==, 0);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/aac/playback", test_playback);
	g_test_add_func("/aac/alac", test_alac);
	g_test_add_func("/aac/output-error", test_output_error);
	g_test_add_func("/aac/cancel", test_cancel);
	g_test_add_func("/aac/eof-with-stuck-output", test_eof_with_stuck_output);
	g_test_add_func("/aac/mp4", test_mp4);
	g_test_add_func("/aac/mp4-trailing-data", test_mp4_trailing_data);
	g_test_add_func("/aac/adts", test_adts);
	g_test_add_func("/aac/reject/malformed", test_malformed);
	g_test_add_data_func("/aac/reject/video",
			     "-f lavfi -i color=s=16x16:d=3 -c:v mpeg4 -c:a aac -f mp4", test_reject);
	g_test_add_data_func("/aac/reject/drm",
			     "-c:a aac -encryption_scheme cenc-aes-ctr "
			     "-encryption_key 00112233445566778899aabbccddeeff "
			     "-encryption_kid 00112233445566778899aabbccddeeff -f mp4", test_reject);
	g_test_add_data_func("/aac/reject/codec", "-c:a ac3 -f mp4", test_reject);
	g_test_add_data_func("/aac/reject/container", "-c:a aac -f matroska", test_reject);
	g_test_add_data_func("/aac/reject/multichannel", "-ac 6 -c:a aac -f mp4", test_reject);
	g_test_add_data_func("/aac/reject/multichannel-adts", "-ac 6 -c:a aac -f adts", test_reject);
	return g_test_run();
}
