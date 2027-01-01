#include <glib/gstdio.h>
#include <unistd.h>
#include "ffaudio-network-common.h"
#include "ffaudio-network-internal.h"
#include "input-harness.h"
#include "input-prebuffer-fixture.h"

static gchar *write_format_change_file(void)
{
	GByteArray *mp3 = ffaudio_network_mp3_format_change();
	g_autofree gchar *dir = g_dir_make_tmp("xmms-ffaudio-transition.XXXXXX",
						 NULL);
	gchar *path;

	g_assert_nonnull(dir);
	path = g_build_filename(dir, "change.mp3", NULL);
	gboolean written = g_file_set_contents(path, (const gchar *) mp3->data,
					       (gssize) mp3->len, NULL);
	g_assert_true(written);
	g_byte_array_unref(mp3);
	return path;
}

static void remove_format_change_file(const gchar *path)
{
	g_autofree gchar *dir = g_path_get_dirname(path);
	int result = g_unlink(path);

	g_assert_cmpint(result, ==, 0);
	result = g_rmdir(dir);
	g_assert_cmpint(result, ==, 0);
}

static void start_paused_transition(InputPlugin *plugin, InputCapture *audio,
				    const gchar *path)
{
	input_harness_set_capacity(audio, 65536);
	input_harness_set_busy(audio, TRUE);
	plugin->play_file(path);
	input_harness_wait_for(&audio->playing_calls, 1,
			       "format transition drain wait");
	g_assert_cmpint(audio->opens, ==, 1);
	g_assert_cmpint(audio->closes, ==, 0);
	g_assert_cmpint(audio->rate, ==, 44100);
	g_assert_cmpint(audio->channels, ==, 1);
	g_assert_cmpuint(audio->writes, >, 0);
	plugin->pause(TRUE);
	g_assert_true(audio->paused);
	g_usleep(50 * 1000);
	g_assert_cmpint(audio->opens, ==, 1);
	g_assert_cmpint(audio->closes, ==, 0);
	g_assert_cmpint(audio->rate, ==, 44100);
	g_assert_cmpint(audio->channels, ==, 1);
}

static void test_transition_pause_resume(void)
{
	g_autofree gchar *path = write_format_change_file();
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	start_paused_transition(plugin, &audio, path);
	guint old_len = audio.pcm->len;

	g_assert_cmpuint(old_len, >, 600000);
	input_harness_set_busy(&audio, FALSE);
	plugin->pause(FALSE);
	g_assert_false(audio.paused);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpint(audio.opens, >=, 2);
	g_assert_cmpint(audio.closes, ==, audio.opens - 1);
	g_assert_cmpint(audio.rate, ==, 48000);
	g_assert_cmpint(audio.channels, ==, 2);
	g_assert_cmpuint(audio.pcm->len, >, old_len);
	g_assert_cmpuint(audio.pcm->len, >=, 900000);
	int opens = audio.opens;
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(audio.opens, ==, opens);
	g_assert_cmpint(audio.closes, ==, opens);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	input_harness_close();
	remove_format_change_file(path);
}

static void test_transition_pause_stop(void)
{
	g_autofree gchar *path = write_format_change_file();
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	start_paused_transition(plugin, &audio, path);
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.rate, ==, 44100);
	g_assert_cmpint(audio.channels, ==, 1);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	input_harness_close();
	remove_format_change_file(path);
}

static void test_transition_pause_seek(void)
{
	g_autofree gchar *path = write_format_change_file();
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	start_paused_transition(plugin, &audio, path);
	plugin->seek(0);
	input_harness_wait_flush(&audio, 0,
				 "seek during paused format transition");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	g_assert_true(audio.paused);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 0);
	g_assert_cmpint(audio.rate, ==, 44100);
	g_assert_cmpint(audio.channels, ==, 1);
	plugin->stop();
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	input_harness_close();
	remove_format_change_file(path);
}

static void test_format_transition_pause(void)
{
	test_transition_pause_resume();
	test_transition_pause_stop();
	test_transition_pause_seek();
}

static void test_format_transition_prebuffer(void)
{
	g_autofree gchar *path = write_format_change_file();
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	InputPrebuffer prebuffer;

	input_prebuffer_install(&prebuffer, plugin->output, 1 << 24);
	start_paused_transition(plugin, &audio, path);
	guint old_len = audio.pcm->len;

	g_assert_cmpuint(old_len, >, 600000);
	input_harness_set_busy(&audio, FALSE);
	plugin->pause(FALSE);
	g_assert_false(audio.paused);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpint(audio.opens, >=, 2);
	g_assert_cmpint(audio.closes, ==, audio.opens - 1);
	g_assert_cmpuint(audio.pcm->len, >, old_len);
	g_assert_cmpuint(audio.pcm->len, >=, 900000);
	input_prebuffer_restore(&prebuffer);
	plugin->stop();
	input_harness_close();
	remove_format_change_file(path);
}

void ffaudio_register_network_format_transition_tests(void)
{
	g_test_add_func("/ffaudio/network/plugin/format-transition-pause",
			test_format_transition_pause);
	g_test_add_func("/ffaudio/network/plugin/format-transition-prebuffer",
			test_format_transition_prebuffer);
}
