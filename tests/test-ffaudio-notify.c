#include <glib/gstdio.h>
#include <gmodule.h>
#include <string.h>
#include "input-harness.h"

#ifndef FFAUDIO_MODULE
#define FFAUDIO_MODULE ""
#endif
#ifndef FIXTURE_NOTIFY_OUTPUT
#define FIXTURE_NOTIFY_OUTPUT ""
#endif

typedef struct
{
	GModule *module;
	OutputPlugin *plugin;
	int (*free_calls)(void);
	int (*write_calls)(void);
	int (*close_calls)(void);
	int (*flush_calls)(void);
	int (*flush_time)(void);
	void (*allow)(int bytes);
	void (*fail)(void);
} NotifyOutput;

static void put_le16(guint8 *out, guint16 value)
{
	out[0] = value;
	out[1] = value >> 8;
}

static void put_le32(guint8 *out, guint32 value)
{
	out[0] = value;
	out[1] = value >> 8;
	out[2] = value >> 16;
	out[3] = value >> 24;
}

static gchar *make_wav(const char *name, guint frames)
{
	guint data_size = frames * 2;
	guint8 header[44];
	GByteArray *wav = g_byte_array_sized_new(sizeof header + data_size);
	gchar *path = g_build_filename(g_get_home_dir(), name, NULL);

	memcpy(header, "RIFF", 4);
	put_le32(header + 4, 36 + data_size);
	memcpy(header + 8, "WAVEfmt ", 8);
	put_le32(header + 16, 16);
	put_le16(header + 20, 1);
	put_le16(header + 22, 1);
	put_le32(header + 24, 48000);
	put_le32(header + 28, 96000);
	put_le16(header + 32, 2);
	put_le16(header + 34, 16);
	memcpy(header + 36, "data", 4);
	put_le32(header + 40, data_size);
	g_byte_array_append(wav, header, sizeof header);
	for (guint i = 0; i < frames; i++)
	{
		guint8 bytes[2];

		put_le16(bytes, (gint16) ((i % 97) * 100));
		g_byte_array_append(wav, bytes, 2);
	}
	gint mkdir_rc = g_mkdir_with_parents(g_get_home_dir(), 0700);
	gboolean wrote = g_file_set_contents(path, (const gchar *) wav->data,
					     wav->len, NULL);
	g_assert_cmpint(mkdir_rc, ==, 0);
	g_assert_true(wrote);
	g_byte_array_unref(wav);
	return path;
}

static NotifyOutput load_notify_output(void)
{
	NotifyOutput out = { 0 };
	gpointer symbol;
	OutputPlugin *(*get_info)(void);

	out.module = g_module_open(FIXTURE_NOTIFY_OUTPUT, G_MODULE_BIND_LOCAL);
	g_assert_nonnull(out.module);
	g_assert_true(g_module_symbol(out.module, "get_oplugin_info", &symbol));
	get_info = (OutputPlugin *(*)(void)) symbol;
	out.plugin = get_info();
	g_assert_nonnull(out.plugin);
	out.plugin->handle = out.module;
	g_assert_true(g_module_symbol(out.module, "fixture_notify_output_free_calls",
				      &symbol));
	out.free_calls = (int (*)(void)) symbol;
	g_module_symbol(out.module, "fixture_notify_output_write_calls", &symbol);
	out.write_calls = (int (*)(void)) symbol;
	g_module_symbol(out.module, "fixture_notify_output_close_calls", &symbol);
	out.close_calls = (int (*)(void)) symbol;
	g_module_symbol(out.module, "fixture_notify_output_flush_calls", &symbol);
	out.flush_calls = (int (*)(void)) symbol;
	g_module_symbol(out.module, "fixture_notify_output_flush_time", &symbol);
	out.flush_time = (int (*)(void)) symbol;
	g_module_symbol(out.module, "fixture_notify_output_allow", &symbol);
	out.allow = (void (*)(int)) symbol;
	g_module_symbol(out.module, "fixture_notify_output_fail", &symbol);
	out.fail = (void (*)(void)) symbol;
	g_assert_nonnull(out.allow);
	g_assert_nonnull(out.fail);
	return out;
}

static void wait_for_counter(int (*getter)(void), int target)
{
	gint64 deadline = g_get_monotonic_time() + 3 * G_TIME_SPAN_SECOND;

	while (getter() < target && g_get_monotonic_time() < deadline)
		g_usleep(1000);
	g_assert_cmpint(getter(), >=, target);
}

static void wait_until_stable(NotifyOutput *out)
{
	gint64 deadline;

	wait_for_counter(out->free_calls, 1);
	wait_for_counter(out->write_calls, 1);
	gint polls = out->free_calls();
	gint writes = out->write_calls();

	deadline = g_get_monotonic_time() + 3 * G_TIME_SPAN_SECOND;
	while (g_get_monotonic_time() < deadline)
	{
		g_usleep(50000);
		if (out->free_calls() == polls && out->write_calls() == writes)
			return;
		polls = out->free_calls();
		writes = out->write_calls();
	}
	g_error("ffaudio producer did not settle at the output ring");
}

static InputPlugin *start_notify_playback(NotifyOutput *out,
					  InputCapture *audio,
					  const gchar *path)
{
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, audio);

	audio->format = FMT_S16_NE;
	audio->channels = 1;
	plugin->output = out->plugin;
	plugin->play_file((char *) path);
	wait_until_stable(out);
	return plugin;
}

static void stop_notify_playback(InputPlugin *plugin, NotifyOutput *out)
{
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(out->close_calls(), ==, 1);
	input_harness_close();
	g_assert_true(g_module_close(out->module));
	out->module = NULL;
}

static void test_notify_waits_without_polling(void)
{
	g_autofree gchar *path = make_wav("notify-wait.wav", 96000);
	NotifyOutput out = load_notify_output();
	InputCapture audio;
	InputPlugin *plugin;
	int polls, writes;

	if (!FFAUDIO_MODULE[0] || !FIXTURE_NOTIFY_OUTPUT[0])
		return;
	plugin = start_notify_playback(&out, &audio, path);
	polls = out.free_calls();
	writes = out.write_calls();
	g_assert_cmpint(writes, >, 0);
	g_usleep(150000);
	g_assert_cmpint(out.free_calls(), ==, polls);
	g_assert_cmpint(out.write_calls(), ==, writes);

	out.allow(8192);
	wait_for_counter(out.write_calls, writes + 1);
	wait_for_counter(out.free_calls, polls + 1);
	stop_notify_playback(plugin, &out);
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_notify_pause_resume_and_stop(void)
{
	g_autofree gchar *path = make_wav("notify-pause.wav", 96000);
	NotifyOutput out = load_notify_output();
	InputCapture audio;
	InputPlugin *plugin;
	int writes;

	if (!FFAUDIO_MODULE[0] || !FIXTURE_NOTIFY_OUTPUT[0])
		return;
	plugin = start_notify_playback(&out, &audio, path);
	writes = out.write_calls();
	plugin->pause(TRUE);
	g_usleep(100000);
	g_assert_cmpint(out.write_calls(), ==, writes);
	plugin->pause(FALSE);
	out.allow(8192);
	wait_for_counter(out.write_calls, writes + 1);
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(out.close_calls(), ==, 1);
	input_harness_close();
	g_assert_true(g_module_close(out.module));
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_notify_seek_flushes(void)
{
	g_autofree gchar *path = make_wav("notify-seek.wav", 96000);
	NotifyOutput out = load_notify_output();
	InputCapture audio;
	InputPlugin *plugin;
	int writes;

	if (!FFAUDIO_MODULE[0] || !FIXTURE_NOTIFY_OUTPUT[0])
		return;
	plugin = start_notify_playback(&out, &audio, path);
	writes = out.write_calls();
	plugin->seek(1);
	wait_for_counter(out.flush_calls, 1);
	g_assert_cmpint(out.flush_time(), ==, 1000);
	out.allow(8192);
	wait_for_counter(out.write_calls, writes + 1);
	stop_notify_playback(plugin, &out);
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_notify_output_failure(void)
{
	g_autofree gchar *path = make_wav("notify-fail.wav", 96000);
	NotifyOutput out = load_notify_output();
	InputCapture audio;
	InputPlugin *plugin;
	gint64 deadline;

	if (!FFAUDIO_MODULE[0] || !FIXTURE_NOTIFY_OUTPUT[0])
		return;
	plugin = start_notify_playback(&out, &audio, path);
	out.fail();
	deadline = g_get_monotonic_time() + 2 * G_TIME_SPAN_SECOND;
	while (plugin->get_time() != -2 && g_get_monotonic_time() < deadline)
		g_usleep(1000);
	g_assert_cmpint(plugin->get_time(), ==, -2);
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(out.close_calls(), ==, 1);
	input_harness_close();
	g_assert_true(g_module_close(out.module));
	g_assert_cmpint(g_remove(path), ==, 0);
}

void audio_output_notify_register_tests(void)
{
	if (!FFAUDIO_MODULE[0] || !FIXTURE_NOTIFY_OUTPUT[0])
		return;
	g_test_add_func("/audio-output/ffaudio/notify-waits-without-polling",
			test_notify_waits_without_polling);
	g_test_add_func("/audio-output/ffaudio/notify-pause-resume-stop",
			test_notify_pause_resume_and_stop);
	g_test_add_func("/audio-output/ffaudio/notify-seek-flush",
			test_notify_seek_flushes);
	g_test_add_func("/audio-output/ffaudio/notify-output-failure",
			test_notify_output_failure);
}
