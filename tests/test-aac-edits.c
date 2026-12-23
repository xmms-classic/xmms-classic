#include <glib/gstdio.h>
#include "audio-fixture.h"
#include "input-harness.h"
#include "test-aac-fixture.h"

static void test_mp4(void)
{
	g_autoptr(AudioFixtureContext) ctx = audio_fixture_context_new("aac-mp4");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "mp4");
	g_autofree gchar *path = aac_fixture_encode_clip(ctx, 14928, 1,
					     AUDIO_FIXTURE_FORMAT_M4A_AAC,
					     "audio.mp4", NULL, &error);
	g_autofree gchar *renamed = g_build_filename(
		audio_fixture_case_dir(ctx), "audio.wav", NULL);
	g_autofree char *title = NULL;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);
	int length;

	g_assert_true(plugin->is_our_file(path));
	g_assert_cmpint(g_rename(path, renamed), ==, 0);
	g_assert_true(plugin->is_our_file(renamed));
	input_harness_set_format("%t by %p");
	plugin->get_song_info(renamed, &title, &length);
	g_assert_cmpstr(title, ==, "Rain by Trio");
	g_assert_cmpint(length, ==, 311);
	plugin->play_file(renamed);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpstr(audio.title, ==, title);
	g_assert_cmpuint(audio.pcm->len, >=, 14928 * 2);
	input_harness_set_format(NULL);
	input_harness_close();
}

static void test_mp4_trailing_data(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("aac-trailing-data");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "trailing");
	g_autofree gchar *clean = aac_fixture_encode_clip(ctx, 14928, 1,
					      AUDIO_FIXTURE_FORMAT_M4A_AAC,
					      "clean.m4a", NULL, &error);
	const AudioFixtureEditInfo *info =
		audio_fixture_edit_info(AUDIO_FIXTURE_EDIT_TRAILING_DATA);
	g_assert_cmpint(info->expectation, ==,
			AUDIO_FIXTURE_EXPECT_EQUIVALENT_DECODED);
	g_autofree gchar *path = audio_fixture_derive(
		ctx, clean, "trailing.m4a", AUDIO_FIXTURE_EDIT_TRAILING_DATA,
		4096, 0x30u, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_assert_true(audio_fixture_edit_equivalent(ctx, clean, path, &error));
	g_assert_no_error(error);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpuint(audio.pcm->len, >=, 14928 * 2);
	input_harness_close();
}

static void test_mp4_broken_optional_tag(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("aac-broken-tag");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "broken-tag");
	g_autofree gchar *clean = aac_fixture_encode_clip(ctx, 14928, 1,
					      AUDIO_FIXTURE_FORMAT_M4A_AAC,
					      "clean.m4a", NULL, &error);
	const AudioFixtureEditInfo *info =
		audio_fixture_edit_info(AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG);
	g_assert_cmpint(info->expectation, ==,
			AUDIO_FIXTURE_EXPECT_METADATA_FALLBACK);
	g_autofree gchar *path = audio_fixture_derive(
		ctx, clean, "broken.m4a",
		AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG, 0, 0, &error);
	g_assert_no_error(error);
	g_assert_true(audio_fixture_edit_equivalent(ctx, clean, path, &error));
	g_assert_no_error(error);
	g_autofree gchar *title = NULL;
	int length = 0;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "broken.m4a");
	g_assert_cmpint(length, ==, 311);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpuint(audio.pcm->len, >=, 14928 * 2);
	input_harness_close();
}

static void test_mp4_damaged_required(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("aac-damaged-required");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "damaged");
	g_autofree gchar *clean = aac_fixture_encode_clip(ctx, 14928, 1,
					      AUDIO_FIXTURE_FORMAT_M4A_AAC,
					      "clean.m4a", NULL, &error);
	const AudioFixtureEditInfo *info = audio_fixture_edit_info(
		AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE);
	g_assert_cmpint(info->expectation, ==,
			AUDIO_FIXTURE_EXPECT_REJECT_OR_RECOVER);
	g_autofree gchar *path = audio_fixture_derive(
		ctx, clean, "damaged.m4a",
		AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE, 0, 0, &error);
	g_assert_no_error(error);
	g_assert_nonnull(path);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

	aac_fixture_reject(plugin, path);
	g_assert_cmpint(audio.opens, ==, 0);
	g_assert_cmpint(audio.info_calls, ==, 0);
	g_assert_cmpuint(audio.pcm->len, ==, 0);
	input_harness_close();
}

void aac_register_edit_tests(void)
{
	g_test_add_func("/aac/mp4", test_mp4);
	g_test_add_func("/aac/mp4-trailing-data", test_mp4_trailing_data);
	g_test_add_func("/aac/mp4-broken-optional-tag",
			test_mp4_broken_optional_tag);
	g_test_add_func("/aac/mp4-damaged-required",
			test_mp4_damaged_required);
}
