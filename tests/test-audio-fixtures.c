#include <glib/gstdio.h>
#include <math.h>
#include <string.h>
#include "audio-fixture.h"
#include "audio-fixture-internal.h"

static AudioFixturePcm tone_silence(guint rate, guint frames)
{
	return (AudioFixturePcm){
		.sample_rate = rate,
		.frames = frames,
		.channels = 2,
		.channel = {
			{ .wave = AUDIO_FIXTURE_TONE, .frequency = 440.0,
			  .amplitude = 0.5 },
			{ .wave = AUDIO_FIXTURE_SILENCE },
		},
	};
}

static AudioFixturePcm mono_tone(guint rate, guint frames)
{
	return (AudioFixturePcm){
		.sample_rate = rate,
		.frames = frames,
		.channels = 1,
		.channel = {
			{ .wave = AUDIO_FIXTURE_TONE, .frequency = 880.0,
			  .amplitude = 0.4 },
		},
	};
}

static AudioFixturePcm impulse_fixture(void)
{
	return (AudioFixturePcm){
		.sample_rate = 44100,
		.frames = 1234,
		.channels = 2,
		.channel = {
			{ .wave = AUDIO_FIXTURE_SILENCE },
			{ .wave = AUDIO_FIXTURE_IMPULSE, .amplitude = 0.75,
			  .impulse_frame = 321 },
		},
	};
}

static void test_pcm_shape(void)
{
	AudioFixturePcm stereo = tone_silence(48000, 14928);
	AudioFixturePcm impulse = impulse_fixture();
	gsize bytes = 0;
	GError *error = NULL;
	g_autofree gint16 *samples = audio_fixture_render_pcm(&stereo, &bytes);

	g_assert_cmpuint(stereo.frames, ==, 14928);
	g_assert_cmpuint(stereo.frames * 1000 / stereo.sample_rate, ==, 311);
	g_assert_cmpuint(bytes, ==, stereo.frames * stereo.channels * 2);
	g_assert_true(audio_fixture_pcm_verify(&stereo, samples, bytes, &error));
	g_assert_no_error(error);
	const gint16 *pcm = samples;

	for (guint frame = 0; frame < stereo.frames; frame++)
		g_assert_cmpint(pcm[frame * 2 + 1], ==, 0);
	g_assert_cmpint(pcm[0], ==, 0);
	g_assert_cmpint(pcm[1], ==, 0);

	g_autofree gint16 *impulse_samples =
		audio_fixture_render_pcm(&impulse, &bytes);
	g_assert_cmpuint(bytes, ==, impulse.frames * impulse.channels * 2);
	g_assert_true(audio_fixture_pcm_verify(&impulse, impulse_samples, bytes,
					       &error));
	g_assert_no_error(error);
	for (guint frame = 0; frame < impulse.frames; frame++)
	{
		g_assert_cmpint(impulse_samples[frame * 2], ==, 0);
		if (frame == impulse.channel[1].impulse_frame)
			g_assert_cmpint(impulse_samples[frame * 2 + 1], !=, 0);
		else
			g_assert_cmpint(impulse_samples[frame * 2 + 1], ==, 0);
	}
	g_assert_cmpint(llround(impulse.channel[1].amplitude * 32767.0), ==,
			impulse_samples[impulse.channel[1].impulse_frame * 2 + 1]);
}

static void test_clean_formats(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("clean-formats");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "wav-stereo");
	AudioFixturePcm stereo = tone_silence(48000, 14928);
	g_autofree gchar *wav = audio_fixture_encode(
		ctx, &stereo, AUDIO_FIXTURE_FORMAT_WAV_PCM_S16LE, "tone.wav",
		"-metadata artist=Trio -metadata title=Rain", &error);
	g_assert_no_error(error);
	g_assert_nonnull(wav);
	g_assert_true(audio_fixture_verify_clean(ctx, &stereo, wav, TRUE,
						 &error));
	g_assert_no_error(error);

	audio_fixture_begin_case(ctx, "m4a-aac");
	AudioFixturePcm short_stereo = tone_silence(48000, 9600);
	g_autofree gchar *aac = audio_fixture_encode(
		ctx, &short_stereo, AUDIO_FIXTURE_FORMAT_M4A_AAC, "tone.m4a",
		"-metadata artist=Trio -metadata title=Rain", &error);
	g_assert_no_error(error);
	g_assert_nonnull(aac);
	g_assert_true(audio_fixture_verify_clean(ctx, &short_stereo, aac, FALSE,
						 &error));
	g_assert_no_error(error);

	audio_fixture_begin_case(ctx, "m4a-alac");
	g_autofree gchar *alac = audio_fixture_encode(
		ctx, &short_stereo, AUDIO_FIXTURE_FORMAT_M4A_ALAC, "tone.m4a",
		"-metadata artist=Trio -metadata title=Rain", &error);
	g_assert_no_error(error);
	g_assert_nonnull(alac);
	g_assert_true(audio_fixture_verify_clean(ctx, &short_stereo, alac, TRUE,
						 &error));
	g_assert_no_error(error);

	audio_fixture_begin_case(ctx, "adts-aac");
	AudioFixturePcm mono = mono_tone(44100, 6615);
	g_autofree gchar *adts = audio_fixture_encode(
		ctx, &mono, AUDIO_FIXTURE_FORMAT_ADTS_AAC, "tone.aac",
		"-write_id3v2 1 -metadata artist=Trio -metadata title=Rain",
		&error);
	g_assert_no_error(error);
	g_assert_nonnull(adts);
	g_assert_true(audio_fixture_verify_clean(ctx, &mono, adts, FALSE,
						 &error));
	g_assert_no_error(error);

	audio_fixture_begin_case(ctx, "impulse");
	AudioFixturePcm impulse_spec = impulse_fixture();
	g_autofree gchar *impulse = audio_fixture_encode(
		ctx, &impulse_spec, AUDIO_FIXTURE_FORMAT_WAV_PCM_S16LE,
		"impulse.wav", NULL, &error);
	g_assert_no_error(error);
	g_assert_nonnull(impulse);
	g_assert_true(audio_fixture_verify_clean(ctx, &impulse_spec, impulse,
						 TRUE, &error));
	g_assert_no_error(error);
}

static void test_edits(void)
{
	g_autoptr(AudioFixtureContext) ctx = audio_fixture_context_new("edits");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "m4a");
	AudioFixturePcm spec = tone_silence(48000, 9600);
	g_autofree gchar *clean = audio_fixture_encode(
		ctx, &spec, AUDIO_FIXTURE_FORMAT_M4A_AAC, "clean.m4a",
		"-metadata artist=Trio -metadata title=Rain", &error);
	g_assert_no_error(error);
	g_assert_nonnull(clean);
	const AudioFixtureEditInfo *trailing =
		audio_fixture_edit_info(AUDIO_FIXTURE_EDIT_TRAILING_DATA);
	g_assert_cmpint(trailing->expectation, ==,
			AUDIO_FIXTURE_EXPECT_EQUIVALENT_DECODED);
	g_assert_cmpstr(audio_fixture_expectation_name(trailing->expectation),
			==, "equivalent-decoded");
	g_autofree gchar *trail_a = audio_fixture_derive(
		ctx, clean, "trailing-a.m4a", AUDIO_FIXTURE_EDIT_TRAILING_DATA,
		4096, 0x12345678u, &error);
	g_assert_no_error(error);
	g_assert_nonnull(trail_a);
	g_autofree gchar *trail_b = audio_fixture_derive(
		ctx, clean, "trailing-b.m4a", AUDIO_FIXTURE_EDIT_TRAILING_DATA,
		4096, 0x12345678u, &error);
	g_assert_no_error(error);
	g_autofree gchar *trail_c = audio_fixture_derive(
		ctx, clean, "trailing-c.m4a", AUDIO_FIXTURE_EDIT_TRAILING_DATA,
		4096, 0x87654321u, &error);
	g_assert_no_error(error);
	g_autofree gchar *a = NULL, *b = NULL, *c = NULL;
	gsize alen, blen, clen;
	gboolean read_a = g_file_get_contents(trail_a, &a, &alen, NULL);
	gboolean read_b = g_file_get_contents(trail_b, &b, &blen, NULL);
	gboolean read_c = g_file_get_contents(trail_c, &c, &clen, NULL);

	g_assert_true(read_a);
	g_assert_true(read_b);
	g_assert_true(read_c);
	g_assert_cmpuint(alen, ==, blen);
	g_assert_cmpmem(a, alen, b, blen);
	g_assert_cmpuint(alen, ==, clen);
	g_assert_true(memcmp(a + alen - 4096, c + clen - 4096, 4096) != 0);
	g_assert_true(audio_fixture_edit_equivalent(ctx, clean, trail_a, &error));
	g_assert_no_error(error);

	const AudioFixtureEditInfo *broken =
		audio_fixture_edit_info(AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG);
	g_assert_cmpint(broken->expectation, ==,
			AUDIO_FIXTURE_EXPECT_METADATA_FALLBACK);
	g_autofree gchar *bad_tag = audio_fixture_derive(
		ctx, clean, "bad-tag.m4a", AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG,
		0, 0, &error);
	g_assert_no_error(error);
	g_assert_nonnull(bad_tag);
	g_assert_true(audio_fixture_edit_equivalent(ctx, clean, bad_tag,
						    &error));
	g_assert_no_error(error);

	const AudioFixtureEditInfo *damaged =
		audio_fixture_edit_info(AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE);
	g_assert_cmpint(damaged->expectation, ==,
			AUDIO_FIXTURE_EXPECT_REJECT_OR_RECOVER);
	g_autofree gchar *broken_required = audio_fixture_derive(
		ctx, clean, "damaged.m4a",
		AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE, 0, 0, &error);
	g_assert_no_error(error);
	g_assert_nonnull(broken_required);

	audio_fixture_begin_case(ctx, "wav");
	g_autofree gchar *clean_wav = audio_fixture_encode(
		ctx, &spec, AUDIO_FIXTURE_FORMAT_WAV_PCM_S16LE, "clean.wav",
		"-metadata artist=Trio -metadata title=Rain", &error);
	g_assert_no_error(error);
	g_autofree gchar *wav_trail = audio_fixture_derive(
		ctx, clean_wav, "trailing.wav", AUDIO_FIXTURE_EDIT_TRAILING_DATA,
		4096, 0x111u, &error);
	g_assert_no_error(error);
	g_assert_true(audio_fixture_edit_equivalent(ctx, clean_wav, wav_trail,
						    &error));
	g_assert_no_error(error);
	g_autofree gchar *wav_bad_tag = audio_fixture_derive(
		ctx, clean_wav, "bad-tag.wav",
		AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG, 0, 0, &error);
	g_assert_no_error(error);
	g_assert_true(audio_fixture_edit_equivalent(ctx, clean_wav, wav_bad_tag,
						    &error));
	g_assert_no_error(error);
	g_autofree gchar *wav_damaged = audio_fixture_derive(
		ctx, clean_wav, "damaged.wav",
		AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE, 0, 0, &error);
	g_assert_no_error(error);
	g_assert_nonnull(wav_damaged);

	audio_fixture_begin_case(ctx, "adts");
	AudioFixturePcm mono = mono_tone(44100, 6615);
	g_autofree gchar *clean_adts = audio_fixture_encode(
		ctx, &mono, AUDIO_FIXTURE_FORMAT_ADTS_AAC, "clean.aac",
		"-write_id3v2 1 -metadata artist=Trio -metadata title=Rain",
		&error);
	g_assert_no_error(error);
	g_autofree gchar *adts_trail = audio_fixture_derive(
		ctx, clean_adts, "trailing.aac",
		AUDIO_FIXTURE_EDIT_TRAILING_DATA, 1024, 0x222u, &error);
	g_assert_no_error(error);
	g_assert_true(audio_fixture_edit_equivalent(ctx, clean_adts, adts_trail,
						    &error));
	g_assert_no_error(error);
	g_autofree gchar *adts_bad_tag = audio_fixture_derive(
		ctx, clean_adts, "bad-tag.aac",
		AUDIO_FIXTURE_EDIT_BROKEN_OPTIONAL_TAG, 0, 0, &error);
	g_assert_no_error(error);
	g_assert_true(audio_fixture_edit_equivalent(ctx, clean_adts,
						    adts_bad_tag, &error));
	g_assert_no_error(error);
	g_autofree gchar *adts_damaged = audio_fixture_derive(
		ctx, clean_adts, "damaged.aac",
		AUDIO_FIXTURE_EDIT_DAMAGE_REQUIRED_STRUCTURE, 0, 0, &error);
	g_assert_no_error(error);
	g_assert_nonnull(adts_damaged);
}

static void test_unsupported(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("unsupported");
	GError *error = NULL;
	gchar *reason = NULL;

	g_assert_true(audio_fixture_format_supported(
		ctx, AUDIO_FIXTURE_FORMAT_WAV_PCM_S16LE, &reason));
	g_assert_null(reason);
	g_assert_true(audio_fixture_format_supported(
		ctx, AUDIO_FIXTURE_FORMAT_M4A_AAC, &reason));
	g_assert_null(reason);
	g_assert_true(audio_fixture_format_supported(
		ctx, AUDIO_FIXTURE_FORMAT_M4A_ALAC, &reason));
	g_assert_null(reason);
	g_assert_false(audio_fixture_format_supported(
		ctx, AUDIO_FIXTURE_FORMAT_APE, &reason));
	g_assert_nonnull(reason);
	g_assert_true(strstr(reason, "unsupported") != NULL);
	g_assert_true(strstr(reason, "decode-only") != NULL);
	g_clear_pointer(&reason, g_free);

	g_assert_false(audio_fixture_require_encoder(ctx, "xmms_no_encoder",
						     &error));
	g_assert_nonnull(error);
	g_assert_true(strstr(error->message, "xmms_no_encoder") != NULL);
	g_assert_true(strstr(error->message, "unavailable") != NULL);
	g_clear_error(&error);

	AudioFixturePcm spec = tone_silence(48000, 480);
	audio_fixture_begin_case(ctx, "ape");
	g_autofree gchar *ape = audio_fixture_encode(
		ctx, &spec, AUDIO_FIXTURE_FORMAT_APE, "unsupported.ape", NULL,
		&error);
	g_assert_null(ape);
	g_assert_nonnull(error);
	g_assert_true(strstr(error->message, "unsupported") != NULL);
	g_assert_true(strstr(error->message, "decode-only") != NULL);
	g_clear_error(&error);
}

static void test_command_failure(void)
{
	GError *error = NULL;
	gchar *output = NULL;
	gsize length = 99;
	gchar *argv[] = { "false", NULL };

	g_assert_false(audio_fixture_run_command(argv, &output, &length, &error));
	g_assert_nonnull(error);
	g_assert_null(output);
	g_assert_cmpuint(length, ==, 0);
	g_clear_error(&error);
	g_assert_false(audio_fixture_run_command(argv, NULL, NULL, &error));
	g_assert_nonnull(error);
	g_clear_error(&error);
}

static void test_temp_cleanup(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("temp-cleanup");
	GError *error = NULL;

	audio_fixture_begin_case(ctx, "first");
	g_autofree gchar *first_dir = g_strdup(audio_fixture_case_dir(ctx));
	AudioFixturePcm spec = mono_tone(48000, 480);
	g_autofree gchar *file = audio_fixture_encode(
		ctx, &spec, AUDIO_FIXTURE_FORMAT_WAV_PCM_S16LE, "one.wav", NULL,
		&error);
	g_assert_no_error(error);
	gboolean exists = g_file_test(file, G_FILE_TEST_EXISTS);

	g_assert_true(exists);
	audio_fixture_begin_case(ctx, "second");
	exists = g_file_test(first_dir, G_FILE_TEST_EXISTS);
	g_assert_false(exists);
	g_autofree gchar *root = g_path_get_dirname(
		audio_fixture_case_dir(ctx));
	audio_fixture_context_free(ctx);
	ctx = NULL;
	exists = g_file_test(root, G_FILE_TEST_EXISTS);
	g_assert_false(exists);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/audio-fixtures/pcm-shape", test_pcm_shape);
	g_test_add_func("/audio-fixtures/clean-formats", test_clean_formats);
	g_test_add_func("/audio-fixtures/edits", test_edits);
	g_test_add_func("/audio-fixtures/unsupported", test_unsupported);
	g_test_add_func("/audio-fixtures/command-failure", test_command_failure);
	g_test_add_func("/audio-fixtures/temp-cleanup", test_temp_cleanup);
	return g_test_run();
}
