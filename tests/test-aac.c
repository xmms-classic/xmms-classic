#include <glib/gstdio.h>
#include "input-harness.h"

static gint capacity, polls, flushed;
static OutputPlugin original;
static InputCapture *capture;

static char *make_fixture(void)
{
	gchar *path = g_build_filename(g_get_home_dir(), "tone.m4a", NULL);
	char *args[] = {
		"ffmpeg", "-nostdin", "-loglevel", "error", "-f", "lavfi",
		"-i", "sine=r=48000:d=3", "-c:a", "aac", "-metadata",
		"artist=Trio", "-metadata", "title=Rain", path, NULL
	};
	GError *error = NULL;
	int status;

	if (g_mkdir_with_parents(g_get_home_dir(), 0700) != 0)
		g_error("Cannot create fixture directory: %s", g_get_home_dir());
	g_spawn_sync(NULL, args, NULL, G_SPAWN_SEARCH_PATH, NULL, NULL,
		     NULL, NULL, &status, &error);
	g_assert_no_error(error);
	g_spawn_check_wait_status(status, &error);
	g_assert_no_error(error);
	return path;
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
	g_assert_cmpint(size % 2, ==, 0);
	g_assert_cmpuint(capture->vis->len, ==, capture->pcm->len + size);
	g_assert_cmpint(capture->vis_time, ==, original.written_time());
	original.write_audio(data, size);
}

static void capture_flush(int time)
{
	original.flush(time);
	g_atomic_int_set(&flushed, time);
}

static void test_playback(void)
{
	g_autofree char *path = make_fixture();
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
	original = *plugin->output;
	plugin->output->buffer_free = buffer_free;
	plugin->output->write_audio = check_write;
	plugin->output->flush = capture_flush;
	plugin->play_file(path);
	while (!g_atomic_int_get(&polls))
		g_usleep(1000);
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	plugin->seek(2);
	plugin->seek(1);
	while (g_atomic_int_get(&flushed) != 1000)
		g_usleep(1000);
	g_assert_cmpint(plugin->get_time(), ==, 1000);
	g_atomic_int_set(&capacity, 513);
	plugin->pause(FALSE);
	g_assert_false(audio.paused);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_atomic_int_set(&capacity, 0);
	g_atomic_int_set(&polls, 0);
	plugin->seek(0);
	while (!g_atomic_int_get(&polls))
		g_usleep(1000);
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->stop();
	*plugin->output = original;
	capture = NULL;

	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.format, ==, FMT_S16_NE);
	g_assert_cmpint(audio.rate, ==, 48000);
	g_assert_cmpint(audio.channels, ==, 1);
	g_assert_cmpstr(audio.title, ==, title);
	g_assert_cmpint(audio.length, ==, length);
	g_assert_cmpint(audio.frequency, ==, audio.rate);
	g_assert_cmpint(audio.info_channels, ==, audio.channels);
	g_assert_cmpint(audio.bitrate, >, 0);
	g_assert_cmpint(audio.flush_time, ==, 0);
	g_assert_cmpuint(audio.pcm->len, >=, 2 * 48000 * 2);
	g_assert_cmpuint(audio.pcm->len, <, 2 * (48000 * 2 + 1024));
	g_assert_cmpmem(audio.vis->data, audio.vis->len, audio.pcm->data, audio.pcm->len);
	g_assert_cmpint(audio.vis_time, >, 2900);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

static int fail_open(AFormat format, int rate, int channels)
{
	return 0;
}

static void test_output_error(void)
{
	g_autofree char *path = make_fixture();
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

	original = *plugin->output;
	plugin->output->open_audio = fail_open;
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -2);
	plugin->stop();
	*plugin->output = original;
	g_assert_cmpint(audio.closes, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/aac/playback", test_playback);
	g_test_add_func("/aac/output-error", test_output_error);
	return g_test_run();
}
