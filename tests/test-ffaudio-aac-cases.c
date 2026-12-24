#include <glib/gstdio.h>
#include <string.h>
#include "audio-fixture-internal.h"
#include "input-harness.h"
#include "test-ffaudio-aac.h"
#include "test-ffaudio-fixture.h"

static gchar *write_derived(AudioFixtureContext *ctx, const char *name,
			    const guint8 *data, gsize length)
{
	gchar *path = g_build_filename(audio_fixture_case_dir(ctx), name, NULL);

	gboolean ok = g_file_set_contents(path, (const gchar *)data, length,
					   NULL);

	g_assert_true(ok);
	return path;
}

static gsize find_fourcc(const guint8 *data, gsize start, gsize end,
			 const char *fourcc)
{
	for (gsize pos = start; pos + 4 <= end; pos++)
		if (!memcmp(data + pos, fourcc, 4))
			return pos;
	g_assert_not_reached();
	return 0;
}

static void test_damaged_required(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-aac-damaged");
	GError *error = NULL;
	const guint frames = 14928;

	audio_fixture_begin_case(ctx, "damaged");
	g_autofree gchar *clean = ffaudio_aac_encode(ctx, "clean.m4a", frames, 1,
					     "-ac 1 -c:a aac -f ipod", NULL,
					     &error);
	g_assert_no_error(error);
	g_autofree gchar *leading = audio_fixture_derive(
		ctx, clean, "leading.m4a",
		AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE, 0, 0, &error);
	g_assert_no_error(error);
	g_autofree gchar *data = NULL;
	gsize length = 0;

	gboolean read = g_file_get_contents(clean, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	gsize moov = find_fourcc((const guint8 *)data, 0, length, "moov") - 4;
	gsize trak = find_fourcc((const guint8 *)data, moov, length, "trak") - 4;
	gsize mdat = find_fourcc((const guint8 *)data, 0, length, "mdat") - 4;
	gsize mdat_size = ((gsize)(guint8)data[mdat] << 24) |
		((gsize)(guint8)data[mdat + 1] << 16) |
		((gsize)(guint8)data[mdat + 2] << 8) |
		(guint8)data[mdat + 3];

	g_autofree gchar *truncated = write_derived(
		ctx, "truncated.m4a", (const guint8 *)data, moov + 16);
	guint8 *nested = g_memdup2(data, length);

	nested[trak] = nested[trak + 1] = nested[trak + 2] = nested[trak + 3] =
		0xff;
	g_autofree gchar *invalid_nested = write_derived(
		ctx, "invalid-nested.m4a", nested, length);
	g_free(nested);
	guint8 *encrypted = g_memdup2(data, length);
	gsize sample = find_fourcc((const guint8 *)data, moov, length, "mp4a");

	memcpy(encrypted + sample, "enca", 4);
	g_autofree gchar *marker = write_derived(
		ctx, "marker.m4a", encrypted, length);
	g_free(encrypted);
	guint8 *late = g_memdup2(data, length);

	g_assert_cmpuint(mdat_size, >, 64);
	memset(late + mdat + mdat_size - 64, 0xff, 64);
	g_autofree gchar *late_corrupt = write_derived(
		ctx, "late-corrupt.m4a", late, length);
	g_free(late);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	ffaudio_fixture_reject(plugin, leading);
	ffaudio_fixture_reject(plugin, truncated);
	ffaudio_fixture_reject(plugin, invalid_nested);
	ffaudio_fixture_reject(plugin, marker);
	g_assert_cmpint(audio.opens, ==, 0);
	g_assert_cmpint(audio.info_calls, ==, 0);
	if (plugin->is_our_file(late_corrupt))
	{
		g_autofree gchar *title = NULL;
		int length_ms = -1;

		plugin->get_song_info(late_corrupt, &title, &length_ms);
		g_assert_nonnull(title);
		plugin->play_file(late_corrupt);
		g_assert_cmpint(input_harness_wait_end(), ==, -1);
		plugin->stop();
		g_assert_cmpuint(audio.pcm->len, <=,
				 frames * sizeof(gint16));
	}
	else
		ffaudio_fixture_reject(plugin, late_corrupt);
	input_harness_close();
}

static void test_late_corrupt_adts(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-aac-late-adts");
	GError *error = NULL;
	const guint frames = 14928;

	audio_fixture_begin_case(ctx, "late-adts");
	g_autofree gchar *clean = ffaudio_aac_encode(ctx, "clean.aac", frames, 1,
					     "-ac 1 -c:a aac -f adts", "",
					     &error);
	g_assert_no_error(error);
	g_autofree gchar *data = NULL;
	gsize length = 0;

	gboolean read = g_file_get_contents(clean, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	g_autofree gchar *late = write_derived(
		ctx, "late.aac", (const guint8 *)data, length - 16);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	gboolean recognized = plugin->is_our_file(late);

	if (recognized)
	{
		plugin->play_file(late);
		g_assert_cmpint(input_harness_wait_end(), ==, -1);
		plugin->stop();
		g_assert_cmpuint(audio.pcm->len, <=,
				 (frames + 2048) * sizeof(gint16));
	}
	else
		ffaudio_fixture_reject(plugin, late);
	input_harness_close();
}

static void check_reject_path(AudioFixtureContext *ctx, const char *name,
			      const char *options)
{
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 14928, 1, 440.0);
	g_autofree gchar *path = audio_fixture_encode_custom(
		ctx, &spec, name, NULL, options, NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	ffaudio_fixture_reject(plugin, path);
	g_assert_cmpint(audio.opens, ==, 0);
	g_assert_cmpint(audio.info_calls, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	input_harness_close();
}

static void test_reject(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-aac-reject");

	audio_fixture_begin_case(ctx, "reject");
	check_reject_path(ctx, "drm.m4a",
		"-c:a aac -encryption_scheme cenc-aes-ctr "
		"-encryption_key 00112233445566778899aabbccddeeff "
		"-encryption_kid 00112233445566778899aabbccddeeff -f mp4");
	check_reject_path(ctx, "ac3.m4a", "-c:a ac3 -f mp4");
	check_reject_path(ctx, "aac.mka", "-c:a aac -f matroska");
	check_reject_path(ctx, "mov.mov", "-c:a aac -f mov");
	check_reject_path(ctx, "multi.m4a", "-ac 6 -c:a aac -f mp4");
	check_reject_path(ctx, "multi.aac", "-ac 6 -c:a aac -f adts");
	g_autofree gchar *malformed = write_derived(
		ctx, "malformed.aac",
		(const guint8 *)"\xff\xf1\x50\x80\x01\x7f\xfcxxx", 10);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	ffaudio_fixture_reject(plugin, malformed);
	g_autofree gchar *dir = g_strdup(audio_fixture_case_dir(ctx));
	g_autofree gchar *video = g_build_filename(dir, "video.m4v", NULL);
	gchar *video_argv[] = {
		"ffmpeg", "-nostdin", "-loglevel", "error", "-y",
		"-f", "lavfi", "-i", "color=c=red:s=16x16:d=0.5",
		"-c:v", "mpeg4", "-brand", "M4V", "-f", "ipod", video, NULL
	};

	ffaudio_aac_run_ffmpeg(video_argv);
	ffaudio_fixture_reject(plugin, video);
	g_autofree gchar *mixed = g_build_filename(dir, "mixed.mp4", NULL);
	gchar *mixed_argv[] = {
		"ffmpeg", "-nostdin", "-loglevel", "error", "-y",
		"-f", "lavfi", "-i", "color=c=red:s=16x16:d=0.5",
		"-f", "lavfi", "-i", "sine=r=48000:d=0.5",
		"-c:v", "mpeg4", "-c:a", "aac", "-f", "mp4", mixed, NULL
	};

	ffaudio_aac_run_ffmpeg(mixed_argv);
	ffaudio_fixture_reject(plugin, mixed);
	g_assert_cmpint(audio.opens, ==, 0);
	g_assert_cmpint(audio.info_calls, ==, 0);
	input_harness_close();
}

static void test_streams_and_m4v(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-aac-streams");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "streams");
	AudioFixturePcm mono = audio_fixture_tone_clip(48000, frames, 1, 440.0);
	AudioFixturePcm stereo = audio_fixture_tone_clip(48000, frames, 2,
							 880.0);
	g_autofree gchar *raw_mono = ffaudio_aac_write_raw(ctx, "mono.s16le", &mono);
	g_autofree gchar *raw_stereo = ffaudio_aac_write_raw(ctx, "stereo.s16le", &stereo);
	g_autofree gchar *dir = g_strdup(audio_fixture_case_dir(ctx));
	g_autofree gchar *mixed = g_build_filename(dir, "mixed.m4a", NULL);
	gchar *mixed_argv[] = {
		"ffmpeg", "-nostdin", "-loglevel", "error", "-y",
		"-f", "s16le", "-ar", "48000", "-ac", "1", "-i", raw_mono,
		"-f", "s16le", "-ar", "48000", "-ac", "2", "-i", raw_stereo,
		"-map", "0:a", "-map", "1:a",
		"-c:a:0", "ac3", "-c:a:1", "aac", "-f", "mp4", mixed, NULL
	};

	ffaudio_aac_run_ffmpeg(mixed_argv);
	g_autofree gchar *two = g_build_filename(dir, "two.m4a", NULL);
	gchar *two_argv[] = {
		"ffmpeg", "-nostdin", "-loglevel", "error", "-y",
		"-f", "s16le", "-ar", "48000", "-ac", "1", "-i", raw_mono,
		"-f", "s16le", "-ar", "48000", "-ac", "2", "-i", raw_stereo,
		"-map", "0:a", "-map", "1:a",
		"-c:a:0", "aac", "-c:a:1", "aac", "-f", "mp4", two, NULL
	};

	ffaudio_aac_run_ffmpeg(two_argv);
	g_autofree gchar *m4v_audio = audio_fixture_encode_custom(
		ctx, &mono, "audio.m4v", "aac",
		"-ac 1 -c:a aac -brand M4V -f ipod", ffaudio_fixture_tags,
		&error);
	g_assert_no_error(error);
	g_autofree gchar *cover = g_build_filename(dir, "cover.png", NULL);
	gchar *cover_argv[] = {
		"ffmpeg", "-nostdin", "-loglevel", "error", "-y",
		"-f", "lavfi", "-i", "color=c=red:s=16x16:d=1",
		"-frames:v", "1", cover, NULL
	};

	ffaudio_aac_run_ffmpeg(cover_argv);
	g_autofree gchar *art = g_build_filename(dir, "art.m4a", NULL);
	gchar *art_argv[] = {
		"ffmpeg", "-nostdin", "-loglevel", "error", "-y",
		"-f", "s16le", "-ar", "48000", "-ac", "1", "-i", raw_mono,
		"-i", cover, "-map", "0:a", "-map", "1:v",
		"-c:a", "aac", "-c:v", "png", "-disposition:v", "attached_pic",
		"-metadata", "artist=Trio", "-metadata", "title=Rain",
		"-f", "ipod", art, NULL
	};

	ffaudio_aac_run_ffmpeg(art_argv);
	g_autofree gchar *title = NULL;
	int length = -1;
	GByteArray *first = ffaudio_aac_capture(FFAUDIO_MODULE, mixed, &title, &length,
					2, 48000);

	g_assert_cmpuint(first->len, ==, frames * 2 * sizeof(gint16));
	g_byte_array_unref(first);
	g_clear_pointer(&title, g_free);
	first = ffaudio_aac_capture(FFAUDIO_MODULE, two, &title, &length, 1, 48000);
	g_assert_cmpuint(first->len, ==, frames * sizeof(gint16));
	g_byte_array_unref(first);
	g_clear_pointer(&title, g_free);
	first = ffaudio_aac_capture(FFAUDIO_MODULE, m4v_audio, &title, &length, 1,
			    48000);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_byte_array_unref(first);
	g_clear_pointer(&title, g_free);
	first = ffaudio_aac_capture(FFAUDIO_MODULE, art, &title, &length, 1, 48000);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_byte_array_unref(first);
}

void ffaudio_aac_register_cases(void)
{
	g_test_add_func("/ffaudio/aac/damaged-required",
			test_damaged_required);
	g_test_add_func("/ffaudio/aac/late-corrupt-adts",
			test_late_corrupt_adts);
	g_test_add_func("/ffaudio/aac/reject", test_reject);
	g_test_add_func("/ffaudio/aac/streams-m4v", test_streams_and_m4v);
}
