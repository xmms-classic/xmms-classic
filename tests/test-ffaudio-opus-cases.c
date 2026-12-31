#include <glib/gstdio.h>
#include <string.h>
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "audio-fixture-internal.h"

static void test_preskip_gain_endtrim(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-opus-gain-trim");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 440.0);

	audio_fixture_begin_case(ctx, "gain-trim");
	g_autofree gchar *plain = ffaudio_fixture_encode_opus(
		ctx, &spec, "plain.opus", ffaudio_fixture_tags, &error);
	g_assert_no_error(error);
	g_autofree gchar *data = NULL;
	gsize length = 0;
	gboolean read = g_file_get_contents(plain, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	GByteArray *bytes = g_byte_array_new();
	g_byte_array_append(bytes, (const guint8 *) data, length);
	g_assert_true(ffaudio_fixture_set_opus_gain(bytes, 1536));
	g_autofree gchar *gained = g_build_filename(
		audio_fixture_case_dir(ctx), "gain.opus", NULL);
	gboolean written = g_file_set_contents(gained,
		(gchar *) bytes->data, bytes->len, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	g_byte_array_unref(bytes);
	AudioFixtureDecoded plain_ref = { 0 }, gain_ref = { 0 };

	g_assert_true(audio_fixture_decode(ctx, plain, &plain_ref, &error));
	g_assert_no_error(error);
	g_assert_true(audio_fixture_decode(ctx, gained, &gain_ref, &error));
	g_assert_no_error(error);
	g_assert_cmpuint(plain_ref.frames, ==, 48000);
	g_assert_cmpuint(gain_ref.frames, ==, 48000);
	g_assert_cmpuint(plain_ref.pcm->len, ==, gain_ref.pcm->len);
	int plain_peak = ffaudio_peak_of(plain_ref.pcm);
	int gain_peak = ffaudio_peak_of(gain_ref.pcm);
	g_assert_cmpfloat((double) gain_peak / plain_peak, >, 1.9);
	g_assert_cmpfloat((double) gain_peak / plain_peak, <, 2.1);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(gained));
	plugin->play_file(gained);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpuint(audio.pcm->len, ==, gain_ref.pcm->len);
	ffaudio_assert_close(audio.pcm->data, audio.pcm->len,
			     gain_ref.pcm->data, gain_ref.pcm->len);
	g_assert_cmpint(audio.length, ==, 1000);
	audio_fixture_decoded_clear(&plain_ref);
	audio_fixture_decoded_clear(&gain_ref);
	input_harness_close();
}

static void test_chained_streams(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-opus-chained");
	GError *error = NULL;
	AudioFixturePcm one = audio_fixture_tone_clip(48000, 48000, 1, 440.0);
	AudioFixturePcm two = audio_fixture_tone_clip(48000, 48000, 1, 880.0);

	audio_fixture_begin_case(ctx, "chained");
	g_autofree gchar *first = audio_fixture_encode_custom(
		ctx, &one, "first.opus", "libopus",
		"-c:a libopus -b:a 64k -serial_offset 1 -f opus",
		ffaudio_fixture_tags, &error);
	g_assert_no_error(error);
	g_autofree gchar *second = audio_fixture_encode_custom(
		ctx, &two, "second.opus", "libopus",
		"-c:a libopus -b:a 64k -serial_offset 2 -f opus",
		"-metadata artist=Other -metadata title=Second", &error);
	g_assert_no_error(error);
	g_autofree gchar *first_data = NULL, *second_data = NULL;
	gsize first_length = 0, second_length = 0;

	gboolean read = g_file_get_contents(first, &first_data, &first_length,
					    &error);

	g_assert_true(read);
	g_assert_no_error(error);
	read = g_file_get_contents(second, &second_data, &second_length, &error);
	g_assert_true(read);
	g_assert_no_error(error);
	GByteArray *chained_bytes = g_byte_array_new();
	g_byte_array_append(chained_bytes, (const guint8 *) first_data,
			    first_length);
	g_byte_array_append(chained_bytes, (const guint8 *) second_data,
			    second_length);
	g_autofree gchar *chained = g_build_filename(
		audio_fixture_case_dir(ctx), "chained.opus", NULL);
	gboolean written = g_file_set_contents(chained,
		(gchar *) chained_bytes->data, chained_bytes->len, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	g_byte_array_unref(chained_bytes);
	AudioFixtureDecoded reference = { 0 };
	g_assert_true(audio_fixture_decode(ctx, chained, &reference, &error));
	g_assert_no_error(error);
	g_assert_cmpuint(reference.frames, ==, 96000);
	g_autofree gchar *title = NULL;
	int duration = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(chained));
	plugin->get_song_info(chained, &title, &duration);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(duration, ==, 1000);
	plugin->play_file(chained);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpuint(audio.pcm->len, ==, reference.pcm->len);
	ffaudio_assert_close(audio.pcm->data, audio.pcm->len,
			     reference.pcm->data, reference.pcm->len);
	audio_fixture_decoded_clear(&reference);
	input_harness_close();
}

static void test_unknown_duration(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-opus-unknown");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 440.0);

	audio_fixture_begin_case(ctx, "unknown-duration");
	g_autofree gchar *plain = ffaudio_fixture_encode_opus(
		ctx, &spec, "base.opus", ffaudio_fixture_tags, &error);
	g_assert_no_error(error);
	g_autofree gchar *data = NULL;
	gsize length = 0;

	gboolean read = g_file_get_contents(plain, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	GByteArray *bytes = g_byte_array_new();
	g_byte_array_append(bytes, (const guint8 *) data, length);
	g_assert_true(ffaudio_fixture_set_ogg_unknown_duration(bytes));
	g_autofree gchar *path = g_build_filename(
		audio_fixture_case_dir(ctx), "unknown.opus", NULL);
	gboolean written = g_file_set_contents(path, (gchar *) bytes->data,
					       bytes->len, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	g_byte_array_unref(bytes);
	g_autofree gchar *title = NULL;
	int duration = 0;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &duration);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(duration, ==, -1);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpint(audio.length, ==, -1);
	g_assert_cmpuint(audio.pcm->len, >, 0);
	g_assert_cmpuint(audio.pcm->len, <=, 48000 * sizeof(gint16));
	g_assert_cmpuint(audio.vis->len, ==, audio.pcm->len);
	input_harness_close();
}

static void test_variations_and_reject(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-opus-variations");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 440.0);

	audio_fixture_begin_case(ctx, "variations");
	g_autofree gchar *clean = ffaudio_fixture_encode_opus(
		ctx, &spec, "clean.opus", ffaudio_fixture_tags, &error);
	g_assert_no_error(error);
	g_autoptr(GByteArray) expected = ffaudio_cli_reference(ctx, clean);
	g_autofree gchar *data = NULL;
	gsize length = 0;

	gboolean read = g_file_get_contents(clean, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	GByteArray *bytes = g_byte_array_new();
	g_byte_array_append(bytes, (const guint8 *) data, length);
	for (guint i = 0; i < 313; i++)
	{
		guint8 value = (i * 37 + 0x29) & 0xff;

		g_byte_array_append(bytes, &value, 1);
	}
	g_autofree gchar *trailing = g_build_filename(
		audio_fixture_case_dir(ctx), "trailing.opus", NULL);
	gboolean written = g_file_set_contents(trailing,
		(gchar *) bytes->data, bytes->len, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	g_byte_array_unref(bytes);
	g_autofree gchar *truncated = g_build_filename(
		audio_fixture_case_dir(ctx), "truncated.opus", NULL);
	written = g_file_set_contents(truncated, data, 64, &error);
	g_assert_true(written);
	g_assert_no_error(error);
	g_autofree gchar *misleading = g_build_filename(
		audio_fixture_case_dir(ctx), "misleading.flac", NULL);
	written = g_file_set_contents(misleading, data, length, &error);
	g_assert_true(written);
	g_assert_no_error(error);
	g_autofree gchar *six_channel = audio_fixture_encode_custom(
		ctx, &spec, "six.opus", "libopus",
		"-ac 6 -c:a libopus -b:a 64k -f opus", NULL, &error);
	g_assert_no_error(error);
	g_autofree gchar *unrelated = audio_fixture_encode_custom(
		ctx, &spec, "unrelated.opus", "ac3",
		"-c:a ac3 -f mp4", NULL, &error);
	g_assert_no_error(error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->play_file(trailing);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpuint(audio.pcm->len, ==, expected->len);
	ffaudio_assert_close(audio.pcm->data, audio.pcm->len,
			     expected->data, expected->len);
	g_autofree gchar *title = NULL;
	int duration = -1;

	g_assert_true(plugin->is_our_file(misleading));
	plugin->get_song_info(misleading, &title, &duration);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(duration, ==, 1000);
	ffaudio_fixture_reject(plugin, truncated);
	ffaudio_fixture_reject(plugin, six_channel);
	ffaudio_fixture_reject(plugin, unrelated);
	ffaudio_fixture_reject(plugin, "file:///example.invalid/track.opus");
	g_assert_true(plugin->is_our_file((char *)"https://example.invalid/a.opus"));
	g_autofree gchar *remote_title = NULL;
	int remote_length = 0;

	plugin->get_song_info((char *)"https://example.invalid/a.opus",
			      &remote_title, &remote_length);
	g_assert_nonnull(remote_title);
	g_assert_cmpint(remote_length, ==, -1);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	input_harness_close();
}


void ffaudio_register_opus_case_tests(void)
{
	g_test_add_func("/ffaudio/opus/preskip-gain-endtrim",
			test_preskip_gain_endtrim);
	g_test_add_func("/ffaudio/opus/chained-streams", test_chained_streams);
	g_test_add_func("/ffaudio/opus/variations-reject",
			test_variations_and_reject);
	g_test_add_func("/ffaudio/opus/unknown-duration", test_unknown_duration);
}
