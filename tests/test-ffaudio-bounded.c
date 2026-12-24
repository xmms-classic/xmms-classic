#include <glib/gstdio.h>
#include <unistd.h>
#include "audio-fixture.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"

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

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/ffaudio/bounded", test_bounded);
	return g_test_run();
}
