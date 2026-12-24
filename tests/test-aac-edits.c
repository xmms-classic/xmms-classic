#include <glib/gstdio.h>
#include <string.h>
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

static GByteArray *capture_aac(const char *path)
{
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

	g_assert_true(plugin->is_our_file((char *)path));
	plugin->play_file((char *)path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	GByteArray *copy = g_byte_array_new();

	g_byte_array_append(copy, audio.pcm->data, audio.pcm->len);
	input_harness_close();
	return copy;
}

static gchar *encode_m4a(AudioFixtureContext *ctx, const char *name,
			 const char *options, GError **error)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 14928, 1, 440.0);

	return audio_fixture_encode_custom(ctx, &spec, name, "aac", options,
					   aac_fixture_tags, error);
}

static void test_mp4_trailing_data(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("aac-trailing-data");
	GError *error = NULL;
	static const char *const variants[] = {
		"-ac 1 -c:a aac -f ipod",
		"-ac 1 -c:a aac -movflags +faststart -f ipod",
	};

	audio_fixture_begin_case(ctx, "trailing");
	for (gsize i = 0; i < G_N_ELEMENTS(variants); i++)
	{
		g_autofree gchar *name = g_strdup_printf("clean%zu.m4a", i);
		g_autofree gchar *clean = encode_m4a(ctx, name, variants[i],
						     &error);

		g_assert_no_error(error);
		const AudioFixtureEditInfo *info =
			audio_fixture_edit_info(AUDIO_FIXTURE_EDIT_TRAILING_DATA);
		g_assert_cmpint(info->expectation, ==,
				AUDIO_FIXTURE_EXPECT_EQUIVALENT_DECODED);
		g_autofree gchar *derive_name = g_strdup_printf(
			"trailing%zu.m4a", i);
		g_autofree gchar *path = audio_fixture_derive(
			ctx, clean, derive_name,
			AUDIO_FIXTURE_EDIT_TRAILING_DATA, 4096, 0x30u, &error);
		g_assert_no_error(error);
		g_assert_true(audio_fixture_edit_equivalent(ctx, clean, path,
							    &error));
		g_assert_no_error(error);
		GByteArray *expected = capture_aac(clean);
		GByteArray *actual = capture_aac(path);

		g_assert_cmpuint(expected->len, ==, 14928 * 2);
		g_assert_cmpuint(actual->len, ==, expected->len);
		g_assert_cmpmem(actual->data, actual->len, expected->data,
				expected->len);
		g_byte_array_unref(actual);
		g_byte_array_unref(expected);
	}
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

static gchar *write_bytes(AudioFixtureContext *ctx, const char *name,
			  const guint8 *data, gsize length)
{
	gchar *path = g_build_filename(audio_fixture_case_dir(ctx), name, NULL);

	gboolean ok = g_file_set_contents(path, (const gchar *)data, length,
					   NULL);

	g_assert_true(ok);
	return path;
}

static void test_mp4_box_rejections(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("aac-box-rejections");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "boxes");
	g_autofree gchar *clean = encode_m4a(
		ctx, "clean.m4a", "-ac 1 -c:a aac -f ipod", &error);
	g_assert_no_error(error);
	g_autofree gchar *data = NULL;
	gsize length = 0;

	gboolean read = g_file_get_contents(clean, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	gsize moov = find_fourcc((const guint8 *)data, 0, length, "moov") - 4;
	gsize trak = find_fourcc((const guint8 *)data, moov, length, "trak") - 4;
	gsize sample = find_fourcc((const guint8 *)data, moov, length, "mp4a");
	g_autofree gchar *truncated = write_bytes(
		ctx, "truncated.m4a", (const guint8 *)data, moov + 16);
	guint8 *nested = g_memdup2(data, length);

	nested[trak] = nested[trak + 1] = nested[trak + 2] = nested[trak + 3] =
		0xff;
	g_autofree gchar *invalid_nested = write_bytes(
		ctx, "invalid-nested.m4a", nested, length);
	g_free(nested);
	guint8 *encrypted = g_memdup2(data, length);

	memcpy(encrypted + sample, "enca", 4);
	g_autofree gchar *marker = write_bytes(
		ctx, "marker.m4a", encrypted, length);
	g_free(encrypted);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

	aac_fixture_reject(plugin, truncated);
	aac_fixture_reject(plugin, invalid_nested);
	aac_fixture_reject(plugin, marker);
	g_assert_cmpint(audio.opens, ==, 0);
	g_assert_cmpint(audio.info_calls, ==, 0);
	input_harness_close();
}

static void test_late_corrupt(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("aac-late-corrupt");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "late-corrupt");
	g_autofree gchar *clean = encode_m4a(
		ctx, "clean.m4a", "-ac 1 -c:a aac -f ipod", &error);
	g_assert_no_error(error);
	g_autofree gchar *data = NULL;
	gsize length = 0;

	gboolean read = g_file_get_contents(clean, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	gsize mdat = find_fourcc((const guint8 *)data, 0, length, "mdat") - 4;
	gsize mdat_size = ((gsize)(guint8)data[mdat] << 24) |
		((gsize)(guint8)data[mdat + 1] << 16) |
		((gsize)(guint8)data[mdat + 2] << 8) |
		(guint8)data[mdat + 3];

	g_assert_cmpuint(mdat_size, >, 64);
	guint8 *late = g_memdup2(data, length);

	memset(late + mdat + mdat_size - 64, 0xff, 64);
	g_autofree gchar *late_path = write_bytes(
		ctx, "late.m4a", late, length);
	g_free(late);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

	if (plugin->is_our_file(late_path))
	{
		plugin->play_file(late_path);
		g_assert_cmpint(input_harness_wait_end(), ==, -1);
		plugin->stop();
		g_assert_cmpuint(audio.pcm->len, <=, 14928 * 2);
	}
	else
		aac_fixture_reject(plugin, late_path);
	input_harness_close();
}

static void test_adts_late_corrupt(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("aac-late-adts");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 14928, 1, 440.0);

	audio_fixture_begin_case(ctx, "late-adts");
	g_autofree gchar *clean = audio_fixture_encode(
		ctx, &spec, AUDIO_FIXTURE_FORMAT_ADTS_AAC, "clean.aac", NULL,
		&error);
	g_assert_no_error(error);
	g_autofree gchar *data = NULL;
	gsize length = 0;

	gboolean read = g_file_get_contents(clean, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);
	g_autofree gchar *late = write_bytes(ctx, "late.aac",
					     (const guint8 *)data, length - 16);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(AAC_MODULE, &audio);

	if (plugin->is_our_file(late))
	{
		plugin->play_file(late);
		g_assert_cmpint(input_harness_wait_end(), ==, -1);
		plugin->stop();
		g_assert_cmpuint(audio.pcm->len, <=, (14928 + 2048) * 2);
	}
	else
		aac_fixture_reject(plugin, late);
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
	g_test_add_func("/aac/mp4-box-rejections", test_mp4_box_rejections);
	g_test_add_func("/aac/late-corrupt", test_late_corrupt);
	g_test_add_func("/aac/adts-late-corrupt", test_adts_late_corrupt);
}
