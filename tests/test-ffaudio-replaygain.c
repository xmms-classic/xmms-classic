#include <glib/gstdio.h>
#include <libxmms/configfile.h>
#include "audio-fixture-internal.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"

static AudioFixturePcm quiet_tone(guint frames, guint channels)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, channels,
						       440.0);

	spec.channel[0].amplitude = 0.25;
	return spec;
}

static void assert_ratio(int peak, int baseline, double scale)
{
	double actual = (double)peak / baseline;

	if (fabs(actual - scale) > 0.04)
	{
		g_test_message("replaygain: peak ratio %.4f, expected %.4f",
			       actual, scale);
		g_assert_cmpfloat(actual, <=, scale + 0.04);
		g_assert_cmpfloat(actual, >=, scale - 0.04);
	}
}

static void test_stereo_parity(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-parity");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "stereo-parity");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 2, 440.0);
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "stereo.ogg", NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	g_autoptr(GByteArray) expected = ffaudio_cli_reference(ctx, path);
	g_assert_cmpuint(expected->len, >=,
			 (frames - FFAUDIO_VORBIS_FRAME_SLACK) * 2 * sizeof(gint16));
	g_autofree gchar *title = NULL;
	int length = -1;
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_assert_true(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(length, ==, 1000);

	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.format, ==, FMT_S16_NE);
	g_assert_cmpint(audio.rate, ==, 48000);
	g_assert_cmpint(audio.channels, ==, 2);
	g_assert_cmpstr(audio.title, ==, "Trio - Rain");
	g_assert_cmpint(audio.length, ==, 1000);
	ffaudio_assert_close(audio.pcm->data, audio.pcm->len,
		     expected->data, expected->len);
	g_assert_cmpuint(audio.vis->len, ==, audio.pcm->len);
	input_harness_close();
}

/* One shared source decode compared across WAV, FLAC, MP3 and Vorbis. */
static void test_four_formats(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-four-formats");
	GError *error = NULL;
	const guint frames = 48000;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 2, 440.0);
	struct
	{
		const char *name;
		const char *options;
		const char *encoder;
	} variants[] = {
		{ "tone.wav", "-ac 2 -c:a pcm_s16le -f wav", "pcm_s16le" },
		{ "tone.flac", "-ac 2 -c:a flac -f flac", "flac" },
		{ "tone.mp3", "-ac 2 -c:a libmp3lame -f mp3", "libmp3lame" },
		{ "tone.ogg", "-ac 2 -c:a libvorbis -f ogg", "libvorbis" },
	};
	gsize lossless_frames = 0;

	audio_fixture_begin_case(ctx, "four-formats");
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	for (gsize i = 0; i < G_N_ELEMENTS(variants); i++)
	{
		g_autofree gchar *path = audio_fixture_encode_custom(
			ctx, &spec, variants[i].name, variants[i].encoder,
			variants[i].options, ffaudio_fixture_tags, &error);

		g_assert_no_error(error);
		g_assert_nonnull(path);
		plugin->play_file(path);
		g_assert_cmpint(input_harness_wait_end(), ==, -1);
		plugin->stop();
		g_assert_cmpint(audio.channels, ==, 2);
		g_assert_cmpint(audio.rate, ==, 48000);
		gsize decoded_frames = audio.pcm->len / (2 * sizeof(gint16));

		g_byte_array_set_size(audio.pcm, 0);
		g_byte_array_set_size(audio.vis, 0);
		g_free(audio.title);
		audio.title = NULL;
		if (i < 3)
		{
			g_assert_cmpuint(decoded_frames, ==, frames);
			lossless_frames = decoded_frames;
		}
		else
		{
			g_assert_cmpuint(decoded_frames, >=,
					 frames - FFAUDIO_VORBIS_FRAME_SLACK);
			g_assert_cmpuint(decoded_frames, <=, lossless_frames);
		}
	}
	input_harness_close();
}

static void test_replaygain_default_off(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-rg-default");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "rg-default-off");
	AudioFixturePcm spec = quiet_tone(frames, 1);
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "gain.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=+6.0 dB' "
		"-metadata replaygain_track_peak=0.250031",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	ffaudio_rg_clear();
	g_autoptr(GByteArray) expected = ffaudio_cli_reference(ctx, path);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	ffaudio_assert_close(audio.pcm->data, audio.pcm->len,
		     expected->data, expected->len);
	g_assert_cmpint(ffaudio_peak_of(audio.pcm), <=, 9000);
	input_harness_close();
}

/* Decode the same fixture twice and compare peaks: once with the
 * default (off) configuration, once with the given preferences. */
static double gain_peak_ratio(AudioFixtureContext *ctx, const char *path,
			      gboolean use_replaygain, int replaygain_mode,
			      gboolean use_anticlip, gboolean use_booster)
{
	int baseline, gained;
	InputCapture audio;
	InputPlugin *plugin;

	ffaudio_rg_clear();
	plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	baseline = ffaudio_peak_of(audio.pcm);
	input_harness_close();

	ffaudio_rg_write(use_replaygain, replaygain_mode, use_anticlip, use_booster);
	plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	gained = ffaudio_peak_of(audio.pcm);
	input_harness_close();
	ffaudio_rg_clear();
	g_assert_cmpuint(audio.pcm->len, >, 0);
	return (double)gained / baseline;
}

static void test_replaygain_track_gain(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-rg-track");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "rg-track-gain");
	AudioFixturePcm spec = quiet_tone(frames, 1);
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "track.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=+6.0 dB'",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	double ratio = gain_peak_ratio(ctx, path, TRUE, 0, FALSE, FALSE);

	assert_ratio((int)(ratio * 8192), 8192, 1.9953);
}

static void test_replaygain_album_gain(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-rg-album");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "rg-album-gain");
	AudioFixturePcm spec = quiet_tone(frames, 1);
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "album.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_album_gain=+2.0 dB' "
		"-metadata 'replaygain_track_gain=+6.0 dB'",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	/* Album mode prefers the album tag; track mode ignores it. */
	double album = gain_peak_ratio(ctx, path, TRUE, 1, FALSE, FALSE);

	assert_ratio((int)(album * 8192), 8192, 1.2589);
	double track = gain_peak_ratio(ctx, path, TRUE, 0, FALSE, FALSE);

	assert_ratio((int)(track * 8192), 8192, 1.9953);
}

static void test_replaygain_album_fallback(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-rg-fallback");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "rg-album-fallback");
	AudioFixturePcm spec = quiet_tone(frames, 1);
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "fallback.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=+6.0 dB'",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	/* Album mode falls back to the track gain when no album tag
	 * exists, exactly like the legacy plugin. */
	double ratio = gain_peak_ratio(ctx, path, TRUE, 1, FALSE, FALSE);

	assert_ratio((int)(ratio * 8192), 8192, 1.9953);
}

static void test_replaygain_legacy_aliases(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-rg-aliases");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "rg-aliases");
	AudioFixturePcm spec = quiet_tone(frames, 1);
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "aliases.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'rg_audiophile=+6.0 dB' -metadata 'rg_radio=+3.0 dB' "
		"-metadata rg_peak=0.6",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	/* Album mode reads rg_audiophile; track mode reads rg_radio. */
	double album = gain_peak_ratio(ctx, path, TRUE, 1, FALSE, FALSE);

	assert_ratio((int)(album * 8192), 8192, 1.9953);
	double track = gain_peak_ratio(ctx, path, TRUE, 0, FALSE, FALSE);

	assert_ratio((int)(track * 8192), 8192, 1.4125);
	/* Anticlipping caps the album gain with rg_peak. */
	double clipped = gain_peak_ratio(ctx, path, TRUE, 1, TRUE, FALSE);

	assert_ratio((int)(clipped * 8192), 8192, 1.0 / 0.6);
}

static void test_replaygain_anticlip(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-rg-anticlip");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "rg-anticlip");
	AudioFixturePcm spec = quiet_tone(frames, 1);
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "anticlip.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=+6.0 dB' "
		"-metadata replaygain_track_peak=0.6",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	/* +6 dB with peak 0.6: uncapped gain would reach 1.2 and is
	 * pulled down to 1/0.6. */
	double clipped = gain_peak_ratio(ctx, path, TRUE, 0, TRUE, FALSE);

	assert_ratio((int)(clipped * 8192), 8192, 1.0 / 0.6);
	/* Without anticlip the raw gain applies. */
	double raw = gain_peak_ratio(ctx, path, TRUE, 0, FALSE, FALSE);

	assert_ratio((int)(raw * 8192), 8192, 1.9953);
}

static void test_replaygain_booster(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-rg-booster");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "rg-booster");
	AudioFixturePcm spec = quiet_tone(frames, 1);
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "booster.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=+6.0 dB'",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	/* The booster doubles the applied gain and soft-clips peaks above
	 * half scale with the legacy tanh curve, so the ratio lands
	 * clearly above the plain gain but below a hard clip. */
	double plain = gain_peak_ratio(ctx, path, TRUE, 0, FALSE, FALSE);
	double boosted = gain_peak_ratio(ctx, path, TRUE, 0, FALSE, TRUE);

	g_assert_cmpfloat(boosted, >, plain * 1.6);
	g_assert_cmpfloat(boosted, <, plain * 2.05);
	/* The booster never engages without a gain tag. */
	g_autofree gchar *plain_path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "plain.ogg", NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(plain_path);
	double untagged = gain_peak_ratio(ctx, plain_path, FALSE, 0, FALSE,
					  TRUE);

	assert_ratio((int)(untagged * 8192), 8192, 1.0);
}

static void test_replaygain_field_validation(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-rg-validation");
	GError *error = NULL;
	const guint frames = 48000;
	AudioFixturePcm spec = quiet_tone(frames, 1);

	audio_fixture_begin_case(ctx, "rg-validation");
	g_autofree gchar *fallback = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "fallback.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=not-a-number' "
		"-metadata replaygain_track_peak=0 "
		"-metadata 'rg_radio=+6.0 dB' -metadata rg_peak=0.6 "
		"-metadata 'replaygain_unknown_gain=+12.0 dB'",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(fallback);
	double ratio = gain_peak_ratio(ctx, fallback, TRUE, 0, TRUE, FALSE);

	assert_ratio((int)(ratio * 8192), 8192, 1.0 / 0.6);

	g_autofree gchar *invalid = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "invalid.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=bogus' "
		"-metadata replaygain_track_peak=-1 "
		"-metadata 'replaygain_album_gain=+6.0 dB' "
		"-metadata 'replaygain_other=+9.0 dB'",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(invalid);
	ratio = gain_peak_ratio(ctx, invalid, TRUE, 0, TRUE, TRUE);
	assert_ratio((int)(ratio * 8192), 8192, 1.0);

	g_autofree gchar *album_fallback = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "album-fallback.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_album_gain=bogus' "
		"-metadata replaygain_album_peak=0 "
		"-metadata 'rg_audiophile=+6.0 dB' "
		"-metadata replaygain_track_peak=0.6",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(album_fallback);
	ratio = gain_peak_ratio(ctx, album_fallback, TRUE, 1, TRUE, FALSE);
	assert_ratio((int)(ratio * 8192), 8192, 1.0 / 0.6);
}

static void test_replaygain_booster_anticlip(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-rg-booster-clip");
	GError *error = NULL;
	const guint frames = 48000;
	AudioFixturePcm spec = quiet_tone(frames, 1);

	audio_fixture_begin_case(ctx, "rg-booster-anticlip");
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "both.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=+6.0 dB' "
		"-metadata replaygain_track_peak=0.6",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	double ratio = gain_peak_ratio(ctx, path, TRUE, 0, TRUE, TRUE);
	double boosted = 0.25 * (1.0 / 0.6) * 2.0;
	double shaped = tanh((boosted - 0.5) / 0.5) * 0.5 + 0.5;
	double expected = shaped / 0.25;

	assert_ratio((int)(ratio * 8192), 8192, expected);
	assert_ratio((int)(ratio * 8192), 8192, 3.16);
}

void ffaudio_register_replaygain_tests(void)
{
	g_test_add_func("/ffaudio/vorbis/stereo-parity", test_stereo_parity);
	g_test_add_func("/ffaudio/vorbis/four-formats", test_four_formats);
	g_test_add_func("/ffaudio/vorbis/replaygain-default-off",
			test_replaygain_default_off);
	g_test_add_func("/ffaudio/vorbis/replaygain-track-gain",
			test_replaygain_track_gain);
	g_test_add_func("/ffaudio/vorbis/replaygain-album-gain",
			test_replaygain_album_gain);
	g_test_add_func("/ffaudio/vorbis/replaygain-album-fallback",
			test_replaygain_album_fallback);
	g_test_add_func("/ffaudio/vorbis/replaygain-aliases",
			test_replaygain_legacy_aliases);
	g_test_add_func("/ffaudio/vorbis/replaygain-anticlip",
			test_replaygain_anticlip);
	g_test_add_func("/ffaudio/vorbis/replaygain-booster",
			test_replaygain_booster);
	g_test_add_func("/ffaudio/vorbis/replaygain-fields-validation",
			test_replaygain_field_validation);
	g_test_add_func("/ffaudio/vorbis/replaygain-booster-anticlip",
			test_replaygain_booster_anticlip);
}
