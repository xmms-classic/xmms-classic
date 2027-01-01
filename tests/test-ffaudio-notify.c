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
	int (*backpressure_calls)(void);
	int (*notify_calls)(void);
	int (*pause_writes)(void);
	int (*device_written_bytes)(void);
	void (*allow)(int bytes);
	void (*fail)(void);
	void (*notify)(void);
	void (*wait_free_calls)(int target);
	void (*wait_write_calls)(int target);
	void (*wait_flush_calls)(int target);
	void (*wait_backpressure_calls)(int target);
	void (*wait_notify_calls)(int target);
	void (*wait_device_written)(int target);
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

static void load_symbol(GModule *module, const char *name, gpointer *out)
{
	g_assert_true(g_module_symbol(module, name, out));
	g_assert_nonnull(*out);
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
#define LOAD_FIELD(type, field, name) \
	do { \
		load_symbol(out.module, "fixture_notify_output_" name, &symbol); \
		out.field = (type) symbol; \
	} while (0)
	LOAD_FIELD(int (*)(void), free_calls, "free_calls");
	LOAD_FIELD(int (*)(void), write_calls, "write_calls");
	LOAD_FIELD(int (*)(void), close_calls, "close_calls");
	LOAD_FIELD(int (*)(void), flush_calls, "flush_calls");
	LOAD_FIELD(int (*)(void), flush_time, "flush_time");
	LOAD_FIELD(int (*)(void), backpressure_calls, "backpressure_calls");
	LOAD_FIELD(int (*)(void), notify_calls, "notify_calls");
	LOAD_FIELD(int (*)(void), pause_writes, "pause_writes");
	LOAD_FIELD(int (*)(void), device_written_bytes,
		   "device_written_bytes");
	LOAD_FIELD(void (*)(int), allow, "allow");
	LOAD_FIELD(void (*)(void), fail, "fail");
	LOAD_FIELD(void (*)(void), notify, "notify");
	LOAD_FIELD(void (*)(int), wait_free_calls, "wait_free_calls");
	LOAD_FIELD(void (*)(int), wait_write_calls, "wait_write_calls");
	LOAD_FIELD(void (*)(int), wait_flush_calls, "wait_flush_calls");
	LOAD_FIELD(void (*)(int), wait_backpressure_calls,
		   "wait_backpressure_calls");
	LOAD_FIELD(void (*)(int), wait_notify_calls, "wait_notify_calls");
	LOAD_FIELD(void (*)(int), wait_device_written, "wait_device_written");
#undef LOAD_FIELD
	return out;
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
	out->wait_backpressure_calls(1);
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
	int polls, writes, notifications;

	if (!FFAUDIO_MODULE[0] || !FIXTURE_NOTIFY_OUTPUT[0])
		return;
	plugin = start_notify_playback(&out, &audio, path);
	polls = out.free_calls();
	writes = out.write_calls();
	notifications = out.notify_calls();
	g_assert_cmpint(writes, >, 0);

	/* A state notification without new ring space must wake the
	   producer exactly once for one recheck, not a timed poll. */
	out.notify();
	out.wait_notify_calls(notifications + 1);
	out.wait_free_calls(polls + 1);
	g_assert_cmpint(out.free_calls(), ==, polls + 1);
	g_assert_cmpint(out.write_calls(), ==, writes);

	out.allow(8192);
	out.wait_write_calls(writes + 1);
	out.wait_free_calls(polls + 2);
	stop_notify_playback(plugin, &out);
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_notify_pause_resume_and_stop(void)
{
	g_autofree gchar *path = make_wav("notify-pause.wav", 96000);
	NotifyOutput out = load_notify_output();
	InputCapture audio;
	InputPlugin *plugin;
	int writes, notifications;

	if (!FFAUDIO_MODULE[0] || !FIXTURE_NOTIFY_OUTPUT[0])
		return;
	plugin = start_notify_playback(&out, &audio, path);
	writes = out.write_calls();
	notifications = out.notify_calls();
	plugin->pause(TRUE);
	out.wait_notify_calls(notifications + 1);
	out.allow(8192);
	out.notify();
	g_assert_cmpint(out.write_calls(), ==, writes);
	g_assert_cmpint(out.pause_writes(), ==, 0);

	plugin->pause(FALSE);
	out.wait_write_calls(writes + 1);
	g_assert_cmpint(out.pause_writes(), ==, 0);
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
	out.wait_flush_calls(1);
	g_assert_cmpint(out.flush_time(), ==, 1000);
	out.allow(8192);
	out.wait_write_calls(writes + 1);
	stop_notify_playback(plugin, &out);
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_notify_output_failure(void)
{
	g_autofree gchar *path = make_wav("notify-fail.wav", 96000);
	NotifyOutput out = load_notify_output();
	InputCapture audio;
	InputPlugin *plugin;

	if (!FFAUDIO_MODULE[0] || !FIXTURE_NOTIFY_OUTPUT[0])
		return;
	plugin = start_notify_playback(&out, &audio, path);
	out.fail();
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
