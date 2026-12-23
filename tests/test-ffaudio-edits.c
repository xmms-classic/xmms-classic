#include <glib/gstdio.h>
#include "audio-fixture.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"

static void test_trailing_data(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-trailing-data");
	GError *error = NULL;
	const guint frames = 14928;

	audio_fixture_begin_case(ctx, "trailing");
	g_autofree gchar *clean = ffaudio_fixture_encode_clip(
		ctx, frames, 1, "clean.wav", NULL, &error);
	const AudioFixtureEditInfo *info =
		audio_fixture_edit_info(AUDIO_FIXTURE_EDIT_TRAILING_DATA);
	g_assert_cmpint(info->expectation, ==,
			AUDIO_FIXTURE_EXPECT_EQUIVALENT_DECODED);
	g_autofree gchar *path = audio_fixture_derive(
		ctx, clean, "trailing.wav", AUDIO_FIXTURE_EDIT_TRAILING_DATA,
		4096, 0x31u, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_assert_true(audio_fixture_edit_equivalent(ctx, clean, path, &error));
	g_assert_no_error(error);
	g_autofree gchar *title = NULL;
	int length = 0;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, ==, 311);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpuint(audio.pcm->len, ==, frames * 2);
	input_harness_close();
}

static void test_broken_optional_tag(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-broken-tag");
	GError *error = NULL;
	const guint frames = 14928;

	audio_fixture_begin_case(ctx, "broken-tag");
	g_autofree gchar *clean = ffaudio_fixture_encode_clip(
		ctx, frames, 1, "clean.wav", NULL, &error);
	const AudioFixtureEditInfo *info =
		audio_fixture_edit_info(AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG);
	g_assert_cmpint(info->expectation, ==,
			AUDIO_FIXTURE_EXPECT_METADATA_FALLBACK);
	g_autofree gchar *path = audio_fixture_derive(
		ctx, clean, "broken.wav",
		AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG, 0, 0, &error);
	g_assert_no_error(error);
	g_assert_true(audio_fixture_edit_equivalent(ctx, clean, path, &error));
	g_assert_no_error(error);
	g_autofree gchar *title = NULL;
	int length = 0;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "broken.wav");
	g_assert_cmpint(length, ==, 311);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpuint(audio.pcm->len, ==, frames * 2);
	input_harness_close();
}

static void test_damaged_required(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-damaged-required");
	GError *error = NULL;
	const guint frames = 14928;

	audio_fixture_begin_case(ctx, "damaged");
	g_autofree gchar *clean = ffaudio_fixture_encode_clip(
		ctx, frames, 1, "clean.wav", NULL, &error);
	const AudioFixtureEditInfo *info = audio_fixture_edit_info(
		AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE);
	g_assert_cmpint(info->expectation, ==,
			AUDIO_FIXTURE_EXPECT_REJECT_OR_RECOVER);
	g_autofree gchar *path = audio_fixture_derive(
		ctx, clean, "damaged.wav",
		AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE, 0, 0, &error);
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

void ffaudio_register_edit_tests(void)
{
	g_test_add_func("/ffaudio/trailing-data", test_trailing_data);
	g_test_add_func("/ffaudio/broken-optional-tag",
			test_broken_optional_tag);
	g_test_add_func("/ffaudio/damaged-required", test_damaged_required);
}
