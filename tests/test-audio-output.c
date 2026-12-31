#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>
#include "titlestring.h"
#include "input-harness.h"

#ifndef AAC_MODULE
#define AAC_MODULE ""
#endif
#ifndef FFAUDIO_MODULE
#define FFAUDIO_MODULE ""
#endif
#ifndef WAV_MODULE
#define WAV_MODULE ""
#endif

typedef enum
{
	FIXTURE_WAV,
	FIXTURE_AAC,
} FixtureKind;

typedef struct
{
	const char *module;
	FixtureKind kind;
} ModuleCase;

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

static gchar *make_wav(const char *name, guint frames, int channels, int rate)
{
	guint data_size = frames * channels * 2;
	guint8 header[44];
	GByteArray *wav = g_byte_array_sized_new(sizeof header + data_size);
	gchar *path = g_build_filename(g_get_home_dir(), name, NULL);

	memcpy(header, "RIFF", 4);
	put_le32(header + 4, 36 + data_size);
	memcpy(header + 8, "WAVEfmt ", 8);
	put_le32(header + 16, 16);
	put_le16(header + 20, 1);
	put_le16(header + 22, channels);
	put_le32(header + 24, rate);
	put_le32(header + 28, rate * channels * 2);
	put_le16(header + 32, channels * 2);
	put_le16(header + 34, 16);
	memcpy(header + 36, "data", 4);
	put_le32(header + 40, data_size);
	g_byte_array_append(wav, header, sizeof header);
	for (guint i = 0; i < frames; i++)
	{
		gint16 sample = (i % 97) * 100;
		for (int channel = 0; channel < channels; channel++)
		{
			guint8 bytes[2];
			put_le16(bytes, sample);
			g_byte_array_append(wav, bytes, 2);
		}
	}
	if (g_mkdir_with_parents(g_get_home_dir(), 0700) != 0)
		g_error("Cannot create fixture directory: %s", g_get_home_dir());
	if (!g_file_set_contents(path, (const gchar *)wav->data,
				wav->len, NULL))
		g_error("Cannot write WAV fixture %s", path);
	g_byte_array_unref(wav);
	return path;
}

static gchar *make_clip(const ModuleCase *module, const char *name, guint ms)
{
	g_autofree gchar *filename = g_strdup_printf(
		"%s.%s", name, module->kind == FIXTURE_WAV ? "wav" : "m4a");

	if (module->kind == FIXTURE_WAV)
		return make_wav(filename, ms * 48, 1, 48000);
	gchar *path = g_build_filename(g_get_home_dir(), filename, NULL);
	g_autofree char *quoted = g_shell_quote(path);
	g_autofree char *command = g_strdup_printf(
		"ffmpeg -nostdin -loglevel error -y -f lavfi -i "
		"sine=r=48000:d=%.3f -c:a aac %s", ms / 1000.0, quoted);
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

static guint clip_bytes(guint ms)
{
	return ms * 48 * 2;
}

static void check_vis(const InputCapture *audio)
{
	g_assert_cmpuint(audio->vis->len, ==, audio->pcm->len);
	if (audio->pcm->len > 0)
		g_assert_cmpmem(audio->vis->data, audio->vis->len,
				audio->pcm->data, audio->pcm->len);
}

static void check_pcm_range(const InputCapture *audio, guint expected)
{
	g_assert_cmpuint(audio->pcm->len, >=, expected * 3 / 4);
	g_assert_cmpuint(audio->pcm->len, <=, expected + 8192);
	check_vis(audio);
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

static void test_wav_short_clip(void)
{
	g_autofree char *path = make_wav("short.wav", 3840, 1, 48000);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(WAV_MODULE, &audio);

	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.rate, ==, 48000);
	g_assert_cmpint(audio.channels, ==, 1);
	g_assert_cmpuint(audio.pcm->len, ==, 3840 * 2);
	g_assert_cmpuint(audio.writes, >, 0);
	check_vis(&audio);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_wav_busy_output(void)
{
	g_autofree char *path = make_wav("busy.wav", 9600, 1, 48000);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(WAV_MODULE, &audio);

	input_harness_set_busy(&audio, TRUE);
	plugin->play_file(path);
	wait_for_eof(plugin, &audio);
	g_assert_cmpint(plugin->get_time(), >=, 0);
	g_assert_cmpint(audio.closes, ==, 0);
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpuint(audio.pcm->len, ==, 9600 * 2);
	check_vis(&audio);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_wav_backpressure_seek(void)
{
	g_autofree char *path = make_wav("seek.wav", 48000, 1, 48000);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(WAV_MODULE, &audio);

	input_harness_set_capacity(&audio, 512);
	input_harness_set_check_vis(&audio, FALSE);
	plugin->play_file(path);
	input_harness_wait_for(&audio.polls, 2, "backpressure");
	g_assert_cmpint(plugin->get_time(), >=, 0);
	plugin->seek(0);
	input_harness_wait_flush(&audio, 0, "seek to start");
	input_harness_set_capacity(&audio, 65536);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.flush_time, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 48000 * 2);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_wav_output_failure(void)
{
	g_autofree char *path = make_wav("failure.wav", 4800, 1, 48000);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(WAV_MODULE, &audio);

	audio.fail_open = TRUE;
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -2);
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 0);
	g_assert_cmpint(audio.info_calls, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	g_assert_cmpuint(audio.vis->len, ==, 0);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_wav_cancel(void)
{
	g_autofree char *path = make_wav("cancel.wav", 48000, 1, 48000);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(WAV_MODULE, &audio);

	input_harness_set_capacity(&audio, 0);
	plugin->play_file(path);
	input_harness_wait_for(&audio.polls, 2, "blocked output");
	g_assert_cmpint(plugin->get_time(), >=, 0);
	gint64 start = g_get_monotonic_time();
	plugin->stop();
	gint64 elapsed = g_get_monotonic_time() - start;

	g_test_message("local stop %ld ms", (long) (elapsed / 1000));
	g_assert_cmpint(elapsed, <, 250 * G_TIME_SPAN_MILLISECOND);
	plugin->stop();
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_permanently_busy(gconstpointer data)
{
	const ModuleCase *module = data;
	guint expected = clip_bytes(200);
	g_autofree char *first = make_clip(module, "first", 200);
	g_autofree char *second = make_clip(module, "second", 200);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(module->module, &audio);

	input_harness_set_busy(&audio, TRUE);
	plugin->play_file(first);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 1);
	check_pcm_range(&audio, expected);
	guint first_len = audio.pcm->len;
	plugin->play_file(second);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 2);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpuint(audio.pcm->len, >=, first_len + expected * 3 / 4);
	check_vis(&audio);
	plugin->stop();
	g_assert_cmpint(audio.closes, ==, 2);
	input_harness_close();
	g_assert_cmpint(g_remove(first), ==, 0);
	g_assert_cmpint(g_remove(second), ==, 0);
}

static void test_lagging_clock(gconstpointer data)
{
	const ModuleCase *module = data;
	g_autofree char *path = make_clip(module, "lagging", 300);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(module->module, &audio);

	input_harness_set_busy(&audio, TRUE);
	input_harness_set_capacity(&audio, 1024 * 1024);
	input_harness_set_output_clock(&audio, 100);
	plugin->play_file(path);
	wait_for_eof(plugin, &audio);
	int written = plugin->output->written_time();
	g_assert_cmpint(written, >, 100);
	g_assert_cmpint(plugin->get_time(), ==, 100);
	input_harness_set_output_clock(&audio, written - 50);
	g_assert_cmpint(plugin->get_time(), ==, written - 50);
	input_harness_set_output_clock(&audio, written);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	input_harness_set_output_clock(&audio, written - 1);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	input_harness_set_output_clock(&audio, 100);
	g_assert_cmpint(plugin->get_time(), ==, 100);
	plugin->stop();
	g_assert_cmpint(audio.closes, ==, 1);
	check_pcm_range(&audio, clip_bytes(300));
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_seek_during_drain(gconstpointer data)
{
	const ModuleCase *module = data;
	g_autofree char *path = make_clip(module, "drain", 2000);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(module->module, &audio);

	input_harness_set_busy(&audio, TRUE);
	input_harness_set_capacity(&audio, 1024 * 1024);
	input_harness_set_output_clock(&audio, 250);
	plugin->play_file(path);
	wait_for_eof(plugin, &audio);
	g_assert_cmpint(plugin->get_time(), ==, 250);
	input_harness_set_capacity(&audio, 0);
	input_harness_set_output_clock(&audio, 250);
	g_atomic_int_set(&audio.playing_calls, 0);
	g_atomic_int_set(&audio.flushes, 0);
	plugin->seek(1);
	input_harness_wait_flush(&audio, 1000, "seek during drain");
	g_assert_cmpint(audio.flush_time, ==, 1000);
	g_assert_cmpint(plugin->get_time(), ==, 250);
	input_harness_wait_for(&audio.polls, 1, "backpressure after seek");
	g_assert_cmpint(plugin->get_time(), ==, 250);
	input_harness_set_capacity(&audio, 1024 * 1024);
	wait_for_eof(plugin, &audio);
	g_assert_cmpint(audio.flush_time, ==, 1000);
	g_assert_cmpint(plugin->get_time(), ==, 250);
	plugin->stop();
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpuint(audio.pcm->len, >=, clip_bytes(2000) * 3 / 4);
	check_vis(&audio);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_short_clip(gconstpointer data)
{
	const ModuleCase *module = data;
	g_autofree char *path = make_clip(module, "short", 150);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(module->module, &audio);

	input_harness_set_busy(&audio, TRUE);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpuint(audio.writes, >, 0);
	check_pcm_range(&audio, clip_bytes(150));
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_output_failure(gconstpointer data)
{
	const ModuleCase *module = data;
	g_autofree char *path = make_clip(module, "failure", 200);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(module->module, &audio);

	audio.fail_open = TRUE;
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -2);
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 0);
	g_assert_cmpint(audio.info_calls, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);

	audio.fail_open = FALSE;
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpint(audio.opens, ==, 2);
	g_assert_cmpint(audio.closes, ==, 1);
	check_pcm_range(&audio, clip_bytes(200));
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void test_prompt_cancellation(gconstpointer data)
{
	const ModuleCase *module = data;
	g_autofree char *path = make_clip(module, "cancel", 2000);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(module->module, &audio);

	input_harness_set_capacity(&audio, 0);
	plugin->play_file(path);
	input_harness_wait_for(&audio.polls, 2, "full output buffer");
	g_assert_cmpint(plugin->get_time(), >=, 0);
	gint64 start = g_get_monotonic_time();
	plugin->stop();
	gint64 elapsed = g_get_monotonic_time() - start;

	g_test_message("local stop %ld ms", (long) (elapsed / 1000));
	g_assert_cmpint(elapsed, <, 250 * G_TIME_SPAN_MILLISECOND);
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	g_assert_cmpuint(audio.vis->len, ==, 0);

	input_harness_set_capacity(&audio, 1024 * 1024);
	input_harness_set_busy(&audio, TRUE);
	input_harness_set_output_clock(&audio, 250);
	plugin->play_file(path);
	wait_for_eof(plugin, &audio);
	start = g_get_monotonic_time();
	plugin->stop();
	elapsed = g_get_monotonic_time() - start;
	g_test_message("draining local stop %ld ms",
		       (long) (elapsed / 1000));
	g_assert_cmpint(elapsed, <, 250 * G_TIME_SPAN_MILLISECOND);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 2);
	g_assert_cmpint(audio.closes, ==, 2);
	g_assert_cmpuint(audio.pcm->len, >=, clip_bytes(2000) * 3 / 4);
	check_vis(&audio);
	input_harness_close();
	g_assert_cmpint(g_remove(path), ==, 0);
}

static void add_module_cases(const ModuleCase *module)
{
	if (module->kind == FIXTURE_WAV)
	{
		g_test_add_data_func("/audio-output/ffaudio/permanently-busy",
				     module, test_permanently_busy);
		g_test_add_data_func("/audio-output/ffaudio/lagging-clock",
				     module, test_lagging_clock);
		g_test_add_data_func("/audio-output/ffaudio/seek-during-drain",
				     module, test_seek_during_drain);
		g_test_add_data_func("/audio-output/ffaudio/short-clip",
				     module, test_short_clip);
		g_test_add_data_func("/audio-output/ffaudio/output-failure",
				     module, test_output_failure);
		g_test_add_data_func("/audio-output/ffaudio/prompt-cancellation",
				     module, test_prompt_cancellation);
		return;
	}
	g_test_add_data_func("/audio-output/aac/permanently-busy", module,
			     test_permanently_busy);
	g_test_add_data_func("/audio-output/aac/lagging-clock", module,
			     test_lagging_clock);
	g_test_add_data_func("/audio-output/aac/seek-during-drain", module,
			     test_seek_during_drain);
	g_test_add_data_func("/audio-output/aac/short-clip", module,
			     test_short_clip);
	g_test_add_data_func("/audio-output/aac/output-failure", module,
			     test_output_failure);
	g_test_add_data_func("/audio-output/aac/prompt-cancellation", module,
			     test_prompt_cancellation);
}

int main(int argc, char **argv)
{
	static const ModuleCase aac = { AAC_MODULE, FIXTURE_AAC };
	static const ModuleCase ffaudio = { FFAUDIO_MODULE, FIXTURE_WAV };
	TitleInput title = {
		.__size = XMMS_TITLEINPUT_SIZE,
		.__version = XMMS_TITLEINPUT_VERSION,
	};

	g_free(xmms_get_titlestring("%t", &title));
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/audio-output/wav/short-clip", test_wav_short_clip);
	g_test_add_func("/audio-output/wav/permanently-busy",
			test_wav_busy_output);
	g_test_add_func("/audio-output/wav/backpressure-seek",
			test_wav_backpressure_seek);
	g_test_add_func("/audio-output/wav/output-failure",
			test_wav_output_failure);
	g_test_add_func("/audio-output/wav/prompt-cancellation",
			test_wav_cancel);
	if (AAC_MODULE[0])
		add_module_cases(&aac);
	if (FFAUDIO_MODULE[0])
		add_module_cases(&ffaudio);
	return g_test_run();
}
