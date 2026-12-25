#include <math.h>
#include <glib/gstdio.h>
#include "audio-fixture-internal.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "Input/ffaudio/equalizer.h"

#define MP3_SAMPLE_TOLERANCE 2

static void assert_close(const guint8 *actual, gsize actual_length,
			 const guint8 *expected, gsize expected_length)
{
	g_assert_cmpuint(actual_length, ==, expected_length);
	g_assert_cmpuint(actual_length % sizeof(gint16), ==, 0);
	const gint16 *a = (const gint16 *)actual;
	const gint16 *b = (const gint16 *)expected;

	for (gsize i = 0; i < actual_length / sizeof(gint16); i++)
	{
		int difference = ABS((int)a[i] - (int)b[i]);

		if (difference > MP3_SAMPLE_TOLERANCE)
		{
			g_test_message("mp3: sample %zu differs by %d", i,
				       difference);
			g_assert_cmpint(difference, <=, MP3_SAMPLE_TOLERANCE);
		}
	}
}

static GByteArray *cli_reference(AudioFixtureContext *ctx, const char *path)
{
	GError *error = NULL;
	AudioFixtureDecoded reference = { 0 };

	g_assert_true(audio_fixture_decode(ctx, path, &reference, &error));
	g_assert_no_error(error);
	return g_byte_array_new_take(reference.pcm->data, reference.pcm->len);
}

static void test_cbr_stereo(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-mp3-cbr");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "cbr-stereo");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 2, 440.0);
	g_autofree gchar *path = ffaudio_fixture_encode_mp3(
		ctx, &spec, "cbr.mp3", NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autoptr(GByteArray) expected = cli_reference(ctx, path);
	g_assert_cmpuint(expected->len, ==, frames * 2 * sizeof(gint16));
	g_autofree gchar *title = NULL;
	int length = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	/* FFmpeg 6.1 reports one extra frame; 8.x trims to the source. */
	g_assert_cmpint(length, >=, 1000);
	g_assert_cmpint(length, <=, 1050);

	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.format, ==, FMT_S16_NE);
	g_assert_cmpint(audio.rate, ==, 48000);
	g_assert_cmpint(audio.channels, ==, 2);
	g_assert_cmpstr(audio.title, ==, "Trio - Rain");
	g_assert_cmpint(audio.length, >=, 1000);
	g_assert_cmpint(audio.length, <=, 1050);
	g_assert_cmpint(audio.bitrate, >, 0);
	assert_close(audio.pcm->data, audio.pcm->len,
		     expected->data, expected->len);
	g_assert_cmpuint(audio.vis->len, ==, audio.pcm->len);
	g_assert_cmpmem(audio.vis->data, audio.vis->len,
			audio.pcm->data, audio.pcm->len);
	g_assert_cmpint(audio.vis_time, >, 0);
	g_assert_cmpint(audio.vis_time, <=, 1000);
	input_harness_close();
}

static void test_vbr_duration(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-mp3-vbr");
	GError *error = NULL;
	const guint frames = 2 * 48000;

	audio_fixture_begin_case(ctx, "vbr-duration");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);
	g_autofree gchar *path = audio_fixture_encode_custom(
		ctx, &spec, "vbr.mp3", "libmp3lame", "-q:a 4 -c:a libmp3lame -f mp3",
		ffaudio_fixture_tags, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autoptr(GByteArray) expected = cli_reference(ctx, path);
	g_assert_cmpuint(expected->len, ==, frames * sizeof(gint16));
	g_autofree gchar *title = NULL;
	int length = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, >=, 2000);
	g_assert_cmpint(length, <=, 2050);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpuint(audio.pcm->len, ==, frames * sizeof(gint16));
	assert_close(audio.pcm->data, audio.pcm->len,
		     expected->data, expected->len);
	input_harness_close();
}

static void test_gapless_mono(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-mp3-gapless");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "gapless");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);
	g_autofree gchar *path = ffaudio_fixture_encode_mp3(
		ctx, &spec, "gapless.mp3", NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autoptr(GByteArray) expected = cli_reference(ctx, path);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpuint(audio.pcm->len, ==, frames * sizeof(gint16));
	assert_close(audio.pcm->data, audio.pcm->len,
		     expected->data, expected->len);
	input_harness_close();
}

static void test_transport_mono(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-mp3-transport");
	GError *error = NULL;
	const guint frames = 3 * 48000;

	audio_fixture_begin_case(ctx, "transport");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);
	g_autofree gchar *path = ffaudio_fixture_encode_mp3(
		ctx, &spec, "transport.mp3", NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autoptr(GByteArray) expected = cli_reference(ctx, path);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_set_capacity(&audio, 0);
	input_harness_set_busy(&audio, TRUE);
	plugin->play_file(path);
	input_harness_wait_for(&audio.polls, 2, "MP3 backpressure");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	plugin->seek(2);
	plugin->seek(1);
	input_harness_wait_flush(&audio, 1000, "MP3 seek to one second");
	g_assert_cmpint(plugin->get_time(), ==, 1000);
	input_harness_set_capacity(&audio, 513);
	plugin->pause(FALSE);
	g_assert_false(audio.paused);

	gint64 deadline = g_get_monotonic_time() + 5 * G_TIME_SPAN_SECOND;
	while (!g_atomic_int_get(&audio.draining))
	{
		int time = plugin->get_time();

		if (time < 0)
			break;
		g_assert_cmpint(time, >=, 1000);
		if (g_get_monotonic_time() >= deadline)
			g_error("MP3 output never reached the end of the track");
		g_usleep(1000);
	}
	gboolean draining = g_atomic_int_get(&audio.draining);

	g_assert_true(draining);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);

	const gsize one_second = 48000 * sizeof(gint16);
	const gsize tail_bytes = expected->len - one_second;
	const gsize tolerance = 1152 * sizeof(gint16);

	g_assert_cmpuint(audio.pcm->len, >=, tail_bytes - tolerance);
	g_assert_cmpuint(audio.pcm->len, <=, tail_bytes + tolerance);
	gsize offset = audio.pcm->len < tail_bytes ?
		tail_bytes - audio.pcm->len : 0;
	const gsize reservoir = 2 * 1152 * sizeof(gint16);

	g_assert_cmpuint(audio.pcm->len, >, reservoir);
	assert_close(audio.pcm->data + reservoir,
		     audio.pcm->len - reservoir,
		     expected->data + one_second - offset + reservoir,
		     audio.pcm->len - reservoir);
	g_assert_cmpuint(audio.vis->len, ==, audio.pcm->len);
	g_assert_cmpint(audio.vis_time, >, 2900);

	input_harness_set_capacity(&audio, 0);
	g_atomic_int_set(&audio.polls, 0);
	plugin->seek(0);
	input_harness_wait_for(&audio.polls, 1, "MP3 restart after EOF");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.flush_time, ==, 0);
	input_harness_close();
}

static void test_reject(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-mp3-reject");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 14928, 1, 440.0);

	audio_fixture_begin_case(ctx, "reject");
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_autofree gchar *other = audio_fixture_encode_custom(
		ctx, &spec, "matroska.mp3", "aac", "-c:a aac -f matroska",
		ffaudio_fixture_tags, &error);
	g_assert_no_error(error);
	g_assert_nonnull(other);
	ffaudio_fixture_reject(plugin, other);

	g_autofree gchar *valid = ffaudio_fixture_encode_mp3(
		ctx, &spec, "valid.mp3", NULL, &error);
	g_assert_no_error(error);
	g_assert_nonnull(valid);
	g_autofree gchar *data = NULL;
	gsize length = 0;
	gboolean read = g_file_get_contents(valid, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	g_assert_cmpuint(length, >, 64);
	g_autofree gchar *broken = g_build_filename(
		audio_fixture_case_dir(ctx), "broken.mp3", NULL);
	gboolean written = g_file_set_contents(broken, data, 64, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	ffaudio_fixture_reject(plugin, broken);
	g_assert_true(plugin->is_our_file((char *)"https://example.invalid/audio.mp3"));
	g_assert_cmpint(audio.opens, ==, 0);
	g_assert_cmpint(audio.info_calls, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	input_harness_close();
}

static void test_damaged_tag(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-mp3-damaged-tag");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "damaged-tag");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);
	g_autofree gchar *path = ffaudio_fixture_encode_mp3(
		ctx, &spec, "tag.mp3", NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autofree gchar *data = NULL;
	gsize length = 0;
	gboolean read = g_file_get_contents(path, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	data[6] = data[7] = data[8] = data[9] = 0xff;
	g_autofree gchar *damaged = g_build_filename(
		audio_fixture_case_dir(ctx), "damaged.mp3", NULL);
	gboolean written = g_file_set_contents(damaged, data, length, &error);

	g_assert_true(written);
	g_assert_no_error(error);

	g_autofree gchar *title = NULL;
	int length_ms = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->get_song_info(damaged, &title, &length_ms);
	g_assert_cmpstr(title, ==, "damaged.mp3");
	g_assert_cmpint(length_ms, >=, 1000);
	g_assert_cmpint(length_ms, <=, 1050);
	plugin->play_file(damaged);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpstr(audio.title, ==, "damaged.mp3");
	g_assert_cmpuint(audio.pcm->len, >=, frames * sizeof(gint16));
	g_assert_cmpuint(audio.pcm->len, <=, (frames + 1536) * sizeof(gint16));
	input_harness_close();
}

static void test_untagged_frames(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-mp3-untagged");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "untagged");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);
	g_autofree gchar *path = audio_fixture_encode_custom(
		ctx, &spec, "untagged.mp3", "libmp3lame",
		"-c:a libmp3lame -f mp3 -id3v2_version 0", NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autofree gchar *data = NULL;
	gsize length = 0;

	gboolean read = g_file_get_contents(path, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	/* MPEG-1 Layer III frame sync, no ID3v2 prefix. */
	g_assert_cmpuint(length, >, 4);
	g_assert_cmphex((guint8)data[0], ==, 0xff);
	g_assert_cmphex((guint8)data[1] & 0xfe, ==, 0xfa);
	g_autoptr(GByteArray) expected = cli_reference(ctx, path);
	g_autofree gchar *title = NULL;
	int length_ms = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length_ms);
	g_assert_cmpstr(title, ==, "untagged.mp3");
	g_assert_cmpint(length_ms, >=, 1000);
	g_assert_cmpint(length_ms, <=, 1050);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpuint(audio.pcm->len, ==, frames * sizeof(gint16));
	assert_close(audio.pcm->data, audio.pcm->len,
		     expected->data, expected->len);
	input_harness_close();
}

static void test_malformed_header(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-mp3-malformed-header");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "malformed-header");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);
	g_autofree gchar *path = ffaudio_fixture_encode_mp3(
		ctx, &spec, "valid.mp3", NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autofree gchar *data = NULL;
	gsize length = 0;

	gboolean read = g_file_get_contents(path, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	gsize offset = 10;

	if (!strncmp(data, "ID3", 3))
		offset += ((guint8)data[6] << 21) |
			  ((guint8)data[7] << 14) |
			  ((guint8)data[8] << 7) | (guint8)data[9];
	g_assert_cmpuint(length, >, offset + 4);
	data[offset] = 0;
	data[offset + 1] &= 0x1f;
	g_autofree gchar *broken = g_build_filename(
		audio_fixture_case_dir(ctx), "malformed.mp3", NULL);

	gboolean written = g_file_set_contents(broken, data, length, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	g_autofree gchar *title = NULL;
	int length_ms = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(broken));
	plugin->get_song_info(broken, &title, &length_ms);
	g_assert_nonnull(title);
	g_assert_cmpint(length_ms, >=, -1);
	g_assert_cmpint(length_ms, <=, 1200);
	plugin->play_file(broken);
	plugin->stop();
	g_assert_cmpint(audio.opens, <=, 1);
	input_harness_close();
}

void ffaudio_register_mp3_tests(void)
{
	g_test_add_func("/ffaudio/mp3/cbr-stereo", test_cbr_stereo);
	g_test_add_func("/ffaudio/mp3/vbr-duration", test_vbr_duration);
	g_test_add_func("/ffaudio/mp3/gapless-mono", test_gapless_mono);
	g_test_add_func("/ffaudio/mp3/transport-mono", test_transport_mono);
	g_test_add_func("/ffaudio/mp3/reject", test_reject);
	g_test_add_func("/ffaudio/mp3/damaged-tag", test_damaged_tag);
	g_test_add_func("/ffaudio/mp3/untagged", test_untagged_frames);
	g_test_add_func("/ffaudio/mp3/malformed-header", test_malformed_header);
}
