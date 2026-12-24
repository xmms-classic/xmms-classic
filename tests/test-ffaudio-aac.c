#include <glib/gstdio.h>
#include <unistd.h>
#include "audio-fixture-internal.h"
#include "input-harness.h"
#include "test-ffaudio-aac.h"
#include "test-ffaudio-fixture.h"

gchar *ffaudio_aac_encode(AudioFixtureContext *ctx, const char *name,
			 guint frames, guint channels, const char *options,
			 const char *tags, GError **error)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, channels,
						       440.0);

	return audio_fixture_encode_custom(ctx, &spec, name, "aac", options,
					   tags ? tags : ffaudio_fixture_tags,
					   error);
}

gchar *ffaudio_aac_write_raw(AudioFixtureContext *ctx, const char *name,
			const AudioFixturePcm *spec)
{
	gsize bytes = 0;
	gint16 *samples = audio_fixture_render_pcm(spec, &bytes);
	gchar *path = g_build_filename(audio_fixture_case_dir(ctx), name, NULL);

	gboolean ok = g_file_set_contents(path, (const gchar *)samples, bytes,
					   NULL);

	g_assert_true(ok);
	g_free(samples);
	return path;
}

void ffaudio_aac_run_ffmpeg(gchar **argv)
{
	GError *error = NULL;

	g_assert_true(audio_fixture_run_command(argv, NULL, NULL, &error));
	g_assert_no_error(error);
}

static GByteArray *play_plugin(const char *module, const char *path,
			       InputCapture *audio, gchar **title, int *length)
{
	InputPlugin *plugin = input_harness_open(module, audio);

	g_assert_true(plugin->is_our_file((char *)path));
	plugin->get_song_info((char *)path, title, length);
	g_assert_nonnull(*title);
	plugin->play_file((char *)path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	GByteArray *copy = g_byte_array_sized_new(audio->pcm->len);

	g_byte_array_append(copy, audio->pcm->data, audio->pcm->len);
	return copy;
}

GByteArray *ffaudio_aac_capture(const char *module, const char *path,
				gchar **title, int *length, guint channels,
				int rate)
{
	InputCapture audio;
	GByteArray *pcm = play_plugin(module, path, &audio, title, length);

	g_assert_cmpint(audio.format, ==, FMT_S16_NE);
	g_assert_cmpint(audio.rate, ==, rate);
	g_assert_cmpint(audio.channels, ==, channels);
	g_assert_cmpuint(audio.vis->len, ==, audio.pcm->len);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	input_harness_close();
	return pcm;
}

static void assert_pcm_equal(const GByteArray *a, const GByteArray *b)
{
	g_assert_cmpuint(a->len, ==, b->len);
	g_assert_cmpmem(a->data, a->len, b->data, b->len);
}

static void check_module_pair(const char *path, const char *name,
			      gsize expected_frames, guint channels,
			      int expected_length, gboolean known_bitrate)
{
	InputCapture audio;
	g_autofree gchar *title = NULL;
	int length = -1;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file((char *)path));
	plugin->get_song_info((char *)path, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, ==, expected_length);
	plugin->play_file((char *)path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpint(audio.format, ==, FMT_S16_NE);
	g_assert_cmpint(audio.rate, ==, 48000);
	g_assert_cmpint(audio.channels, ==, channels);
	g_assert_cmpstr(audio.title, ==, "Trio - Rain");
	g_assert_cmpint(audio.length, ==, expected_length);
	if (known_bitrate)
		g_assert_cmpint(audio.bitrate, >, 0);
	else
		g_assert_cmpint(audio.bitrate, ==, -1);
	g_assert_cmpuint(audio.pcm->len, ==,
			 expected_frames * channels * sizeof(gint16));
	g_assert_cmpuint(audio.vis->len, ==, audio.pcm->len);
	GByteArray *ff = g_byte_array_sized_new(audio.pcm->len);

	g_byte_array_append(ff, audio.pcm->data, audio.pcm->len);
	input_harness_close();
	if (AAC_MODULE[0])
	{
		g_autofree gchar *legacy_title = NULL;
		int legacy_length = -1;
		GByteArray *legacy = ffaudio_aac_capture(
			AAC_MODULE, path, &legacy_title, &legacy_length,
			channels, 48000);

		g_assert_cmpstr(legacy_title, ==, "Trio - Rain");
		g_assert_cmpint(legacy_length, ==, expected_length);
		assert_pcm_equal(ff, legacy);
		g_byte_array_unref(legacy);
	}
	g_byte_array_unref(ff);
	g_test_message("aac harness: %s ok", name);
}

static void test_harness_both(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-aac-harness");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "harness");
	g_autofree gchar *aac = ffaudio_aac_encode(ctx, "tone.m4a", frames, 1,
					   "-ac 1 -c:a aac -f ipod", NULL,
					   &error);
	g_assert_no_error(error);
	AudioFixturePcm stereo = audio_fixture_tone_clip(48000, frames, 2,
							 440.0);
	g_autofree gchar *alac = audio_fixture_encode_custom(
		ctx, &stereo, "lossless.m4a", "alac",
		"-ac 2 -c:a alac -f ipod", ffaudio_fixture_tags, &error);
	g_assert_no_error(error);
	g_autofree gchar *adts = ffaudio_aac_encode(
		ctx, "tone.aac", frames, 1,
		"-ac 1 -c:a aac -write_id3v2 1 -f adts", NULL, &error);
	g_assert_no_error(error);
	AudioFixtureDecoded reference = { 0 };

	g_assert_true(audio_fixture_decode(ctx, adts, &reference, &error));
	g_assert_no_error(error);
	gsize adts_frames = reference.pcm->len / sizeof(gint16);

	audio_fixture_decoded_clear(&reference);
	check_module_pair(aac, "m4a-aac", frames, 1, 1000, TRUE);
	check_module_pair(alac, "m4a-alac", frames, 2, 1000, TRUE);
	check_module_pair(adts, "adts-aac", adts_frames, 1, -1, FALSE);
}

static void check_failures(const char *module, const char *path)
{
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(module, &audio);

	audio.fail_open = TRUE;
	plugin->play_file((char *)path);
	g_assert_cmpint(input_harness_wait_end(), ==, -2);
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 0);
	g_assert_cmpint(audio.info_calls, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	input_harness_close();

	plugin = input_harness_open(module, &audio);
	input_harness_set_capacity(&audio, 0);
	plugin->play_file((char *)path);
	input_harness_wait_for(&audio.polls, 2, "AAC cancellation");
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_atomic_int_set(&audio.polls, 0);
	plugin->play_file((char *)path);
	input_harness_wait_for(&audio.polls, 1, "AAC reopen");
	plugin->pause(TRUE);
	plugin->cleanup();
	g_assert_cmpint(audio.opens, ==, 2);
	g_assert_cmpint(audio.closes, ==, 2);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	g_assert_cmpuint(audio.vis->len, ==, 0);
	input_harness_close();
}

static void test_failures_both(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-aac-failures");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "failures");
	g_autofree gchar *path = ffaudio_aac_encode(ctx, "tone.m4a", 14928, 1,
					    "-ac 1 -c:a aac -f ipod", NULL,
					    &error);
	g_assert_no_error(error);
	check_failures(FFAUDIO_MODULE, path);
	if (AAC_MODULE[0])
		check_failures(AAC_MODULE, path);
}

static void test_transport(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-aac-transport");
	GError *error = NULL;
	const guint frames = 3 * 48000;

	audio_fixture_begin_case(ctx, "transport");
	g_autofree gchar *path = ffaudio_aac_encode(ctx, "transport.m4a", frames, 1,
					    "-ac 1 -c:a aac -f ipod", NULL,
					    &error);
	g_assert_no_error(error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_set_capacity(&audio, 0);
	input_harness_set_busy(&audio, TRUE);
	plugin->play_file(path);
	input_harness_wait_for(&audio.polls, 2, "AAC backpressure");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	plugin->seek(2);
	plugin->seek(1);
	input_harness_wait_flush(&audio, 1000, "AAC seek to one second");
	g_assert_cmpint(plugin->get_time(), ==, 1000);
	input_harness_set_capacity(&audio, 513);
	plugin->pause(FALSE);
	g_assert_false(audio.paused);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpuint(audio.pcm->len / sizeof(gint16), >=, 2 * 48000);
	g_assert_cmpuint(audio.vis->len, ==, audio.pcm->len);
	input_harness_set_capacity(&audio, 0);
	g_atomic_int_set(&audio.polls, 0);
	plugin->seek(0);
	input_harness_wait_for(&audio.polls, 1, "AAC restart after EOF");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	input_harness_close();

	g_autoptr(AudioFixtureContext) drain_ctx =
		audio_fixture_context_new("ffaudio-aac-drain");
	const guint short_frames = 14928;
	const gint buffer_bytes = 48000 * 2 * 500 / 1000;

	audio_fixture_begin_case(drain_ctx, "drain");
	g_autofree gchar *short_path = ffaudio_aac_encode(drain_ctx, "drain.m4a",
						  short_frames, 1,
						  "-ac 1 -c:a aac -f ipod",
						  NULL, &error);
	g_assert_no_error(error);
	plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	input_harness_start_drain_clock(&audio, buffer_bytes, 5);
	plugin->play_file(short_path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.drain_time_ms, >=, 311);
	g_assert_cmpuint(audio.pcm->len, <=, buffer_bytes);
	g_assert_cmpuint(audio.pcm->len, ==,
			 short_frames * sizeof(gint16));
	plugin->stop();
	input_harness_close();
}

static gchar *encode_adts_with_tag(AudioFixtureContext *ctx,
				   const char *name, guint frames,
				   const char *extra, GError **error)
{
	gchar *path = ffaudio_aac_encode(ctx, name, frames, 1,
				 "-ac 1 -c:a aac -write_id3v2 1 -f adts",
				 extra, error);

	if (!path)
		return NULL;
	return path;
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
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-aac-adts");
	GError *error = NULL;
	const guint frames = 14928;

	audio_fixture_begin_case(ctx, "adts");
	g_autofree gchar *plain = ffaudio_aac_encode(ctx, "plain.aac", frames, 1,
					     "-ac 1 -c:a aac -f adts", "",
					     &error);
	g_assert_no_error(error);
	g_autofree char *raw_frames = NULL;
	gsize size = 0;

	if (!g_file_get_contents(plain, &raw_frames, &size, NULL))
		g_error("Cannot read ADTS frames");
	g_autofree gchar *tagged = encode_adts_with_tag(
		ctx, "tagged.aac", frames,
		"-metadata artist=Trio -metadata title=Rain", &error);
	g_assert_no_error(error);
	g_autofree gchar *title = NULL;
	int length = 0;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->get_song_info(plain, &title, &length);
	g_assert_cmpstr(title, ==, "plain.aac");
	g_assert_cmpint(length, ==, -1);
	g_clear_pointer(&title, g_free);
	plugin->get_song_info(tagged, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, ==, -1);
	plugin->play_file(plain);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpstr(audio.title, ==, "plain.aac");
	g_assert_cmpint(audio.length, ==, -1);
	g_assert_cmpint(audio.bitrate, ==, -1);
	g_assert_cmpuint(audio.pcm->len / sizeof(gint16), >=, frames);
	g_assert_cmpuint(audio.pcm->len / sizeof(gint16), <=, frames + 2048);
	g_clear_pointer(&title, g_free);
	input_harness_close();

	g_autofree gchar *tagged_data = NULL;
	gsize tagged_length = 0;

	gboolean read = g_file_get_contents(tagged, &tagged_data, &tagged_length,
					    &error);

	g_assert_true(read);
	g_assert_no_error(error);
	g_autofree gchar *bounded = g_build_filename(
		audio_fixture_case_dir(ctx), "bounded.aac", NULL);
	GByteArray *bytes = g_byte_array_new();

	g_byte_array_append(bytes, (const guint8 *)tagged_data,
			    tagged_length);
	for (gsize i = 0; i < 8 * 1024 * 1024; i += size)
		g_byte_array_append(bytes, (const guint8 *)raw_frames, size);
	gboolean written = g_file_set_contents(bounded,
					       (const gchar *)bytes->data,
					       bytes->len, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	g_byte_array_unref(bytes);
	plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	guint64 before = bytes_read();

	g_assert_true(plugin->is_our_file(bounded));
	g_assert_cmpuint(bytes_read() - before, <=, 132 * 1024);
	before = bytes_read();
	g_clear_pointer(&title, g_free);
	plugin->get_song_info(bounded, &title, &length);
	g_assert_cmpuint(bytes_read() - before, <=, 132 * 1024);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, ==, -1);
	input_harness_close();
}

static void test_trailing(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-aac-trailing");
	GError *error = NULL;
	const guint frames = 14928;
	static const char *const variants[] = {
		"-ac 1 -c:a aac -f ipod",
		"-ac 1 -c:a aac -movflags +faststart -f ipod",
	};

	audio_fixture_begin_case(ctx, "trailing");
	for (gsize i = 0; i < G_N_ELEMENTS(variants); i++)
	{
		g_autofree gchar *name = g_strdup_printf("clean%zu.m4a", i);
		g_autofree gchar *clean = ffaudio_aac_encode(ctx, name, frames, 1,
						     variants[i], NULL, &error);
		g_assert_no_error(error);
		g_autofree gchar *trailing = audio_fixture_derive(
			ctx, clean, i ? "fast-trailing.m4a" : "trailing.m4a",
			AUDIO_FIXTURE_EDIT_TRAILING_DATA, 4096, 0x30u, &error);
		g_assert_no_error(error);
		g_assert_true(audio_fixture_edit_equivalent(ctx, clean, trailing,
							    &error));
		g_assert_no_error(error);
		g_autofree gchar *title = NULL;
		int length = -1;
		GByteArray *expected = ffaudio_aac_capture(FFAUDIO_MODULE, clean, &title,
						   &length, 1, 48000);
		g_autofree gchar *trailing_title = NULL;
		int trailing_length = -1;
		GByteArray *actual = ffaudio_aac_capture(FFAUDIO_MODULE, trailing,
						 &trailing_title,
						 &trailing_length, 1, 48000);

		g_assert_cmpstr(trailing_title, ==, title);
		g_assert_cmpint(trailing_length, ==, length);
		assert_pcm_equal(actual, expected);
		g_assert_cmpuint(actual->len, ==, frames * sizeof(gint16));
		g_byte_array_unref(actual);
		g_byte_array_unref(expected);
	}
}

static void test_broken_optional_tag(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-aac-broken-tag");
	GError *error = NULL;
	const guint frames = 14928;

	audio_fixture_begin_case(ctx, "broken-tag");
	g_autofree gchar *clean = ffaudio_aac_encode(ctx, "clean.m4a", frames, 1,
					     "-ac 1 -c:a aac -f ipod", NULL,
					     &error);
	g_assert_no_error(error);
	g_autofree gchar *path = audio_fixture_derive(
		ctx, clean, "broken.m4a", AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG,
		0, 0, &error);
	g_assert_no_error(error);
	g_assert_true(audio_fixture_edit_equivalent(ctx, clean, path, &error));
	g_assert_no_error(error);
	g_autofree gchar *title = NULL;
	int length = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "broken.m4a");
	g_assert_cmpint(length, ==, 311);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpuint(audio.pcm->len, ==, frames * sizeof(gint16));
	input_harness_close();
}

void ffaudio_register_aac_tests(void)
{
	g_test_add_func("/ffaudio/aac/harness-both", test_harness_both);
	g_test_add_func("/ffaudio/aac/failures-both", test_failures_both);
	g_test_add_func("/ffaudio/aac/transport", test_transport);
	g_test_add_func("/ffaudio/aac/adts", test_adts);
	g_test_add_func("/ffaudio/aac/trailing", test_trailing);
	g_test_add_func("/ffaudio/aac/broken-optional-tag",
			test_broken_optional_tag);
	ffaudio_aac_register_cases();
}
