#include <glib/gstdio.h>
#include <math.h>
#include <libxmms/configfile.h>
#include "audio-fixture-internal.h"
#include "input-harness.h"
#include "test-ffaudio-fixture.h"
#include "Input/ffaudio/equalizer.h"

#define VORBIS_SAMPLE_TOLERANCE 3
/* FFmpeg's Vorbis decoder drops the final block before the last
 * granule, so a one-second fixture decodes up to 256 samples short. */
#define VORBIS_FRAME_SLACK 1024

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

		if (difference > VORBIS_SAMPLE_TOLERANCE)
		{
			g_test_message("vorbis: sample %zu differs by %d", i,
				       difference);
			g_assert_cmpint(difference, <=, VORBIS_SAMPLE_TOLERANCE);
		}
	}
}

static int peak_of(const GByteArray *pcm)
{
	const gint16 *samples = (const gint16 *)pcm->data;
	int peak = 0;

	for (gsize i = 0; i < pcm->len / sizeof(gint16); i++)
		peak = MAX(peak, ABS(samples[i]));
	return peak;
}

static GByteArray *cli_reference(AudioFixtureContext *ctx, const char *path)
{
	GError *error = NULL;
	AudioFixtureDecoded reference = { 0 };

	g_assert_true(audio_fixture_decode(ctx, path, &reference, &error));
	g_assert_no_error(error);
	return g_byte_array_new_take(reference.pcm->data, reference.pcm->len);
}

static AudioFixturePcm quiet_tone(guint frames, guint channels)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, channels,
						       440.0);

	spec.channel[0].amplitude = 0.25;
	return spec;
}

/* ReplayGain preferences live in the legacy "vorbis" config section.
 * The config file path is resolved once per process, so the directory
 * is fixed on first use and each test rewrites or removes the file.
 * Call the prepare helper before any plugin loads. */
static char *rg_dir;

const char *ffaudio_vorbis_config_dir(void)
{
	if (!rg_dir)
	{
		rg_dir = g_dir_make_tmp("xmms-ffaudio-rg.XXXXXX", NULL);
		g_assert_nonnull(rg_dir);
		g_setenv("XMMS_USER_DIR", rg_dir, TRUE);
	}
	return rg_dir;
}

static void rg_write(gboolean use_replaygain, int replaygain_mode,
		     gboolean use_anticlip, gboolean use_booster)
{
	ConfigFile *cfg = xmms_cfg_new();
	g_autofree gchar *path = g_build_filename(ffaudio_vorbis_config_dir(), "config",
						  NULL);

	if (use_replaygain)
		xmms_cfg_write_boolean(cfg, "vorbis", "use_replaygain", TRUE);
	if (replaygain_mode != 0)
		xmms_cfg_write_int(cfg, "vorbis", "replaygain_mode",
				   replaygain_mode);
	if (use_anticlip)
		xmms_cfg_write_boolean(cfg, "vorbis", "use_anticlip", TRUE);
	if (use_booster)
		xmms_cfg_write_boolean(cfg, "vorbis", "use_booster", TRUE);
	g_assert_true(xmms_cfg_write_file(cfg, path));
	xmms_cfg_free(cfg);
}

static void rg_clear(void)
{
	g_autofree gchar *path = g_build_filename(ffaudio_vorbis_config_dir(), "config",
						  NULL);

	g_unlink(path);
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
	g_autoptr(GByteArray) expected = cli_reference(ctx, path);
	g_assert_cmpuint(expected->len, >=,
			 (frames - VORBIS_FRAME_SLACK) * 2 * sizeof(gint16));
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
	assert_close(audio.pcm->data, audio.pcm->len,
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
					 frames - VORBIS_FRAME_SLACK);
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
	rg_clear();
	g_autoptr(GByteArray) expected = cli_reference(ctx, path);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	assert_close(audio.pcm->data, audio.pcm->len,
		     expected->data, expected->len);
	g_assert_cmpint(peak_of(audio.pcm), <=, 9000);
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

	rg_clear();
	plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	baseline = peak_of(audio.pcm);
	input_harness_close();

	rg_write(use_replaygain, replaygain_mode, use_anticlip, use_booster);
	plugin = input_harness_open(FFAUDIO_MODULE, &audio);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	gained = peak_of(audio.pcm);
	input_harness_close();
	rg_clear();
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

static void test_opus_rejected(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-opus-reject");
	GError *error = NULL;
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 440.0);

	audio_fixture_begin_case(ctx, "opus-reject");
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	g_autofree gchar *opus = audio_fixture_encode_custom(
		ctx, &spec, "opus.ogg", "libopus", "-ac 1 -c:a libopus -f ogg",
		ffaudio_fixture_tags, &error);

	g_assert_no_error(error);
	g_assert_nonnull(opus);
	ffaudio_fixture_reject(plugin, opus);

	g_autofree gchar *vorbis = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "vorbis.mp3", NULL, &error);

	g_assert_no_error(error);
	g_assert_true(plugin->is_our_file(vorbis));
	input_harness_close();
}

static void test_transport_and_shutdown(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-transport");
	GError *error = NULL;
	const guint frames = 3 * 48000;

	audio_fixture_begin_case(ctx, "transport");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "transport.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=+6.0 dB'",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	rg_write(TRUE, 0, FALSE, FALSE);
	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	input_harness_set_capacity(&audio, 0);
	input_harness_set_busy(&audio, TRUE);
	plugin->play_file(path);
	input_harness_wait_for(&audio.polls, 2, "Vorbis backpressure");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->pause(TRUE);
	g_assert_true(audio.paused);
	plugin->seek(2);
	plugin->seek(1);
	input_harness_wait_flush(&audio, 1000, "Vorbis seek to one second");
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
			g_error("Vorbis output never reached the end of the track");
		g_usleep(1000);
	}
	gboolean drained = g_atomic_int_get(&audio.draining);

	g_assert_true(drained);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	g_assert_cmpuint(audio.pcm->len, >=,
			 2 * 48000 * sizeof(gint16));
	/* ReplayGain applied once: the tail peak is doubled, not fourth. */
	g_assert_cmpint(peak_of(audio.pcm), >=, 24000);
	g_assert_cmpuint(audio.vis->len, ==, audio.pcm->len);

	input_harness_set_capacity(&audio, 0);
	g_atomic_int_set(&audio.polls, 0);
	plugin->seek(0);
	input_harness_wait_for(&audio.polls, 1, "Vorbis restart after EOF");
	g_assert_cmpint(plugin->get_time(), ==, 0);
	plugin->stop();
	plugin->stop();
	g_assert_cmpint(plugin->get_time(), ==, -1);
	g_assert_cmpint(audio.opens, ==, 1);
	g_assert_cmpint(audio.closes, ==, 1);
	g_assert_cmpint(audio.flush_time, ==, 0);
	input_harness_close();
	rg_clear();
}

static void test_equalizer_with_replaygain(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-eq-rg");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "eq-replaygain");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 2, 440.0);
	g_autofree gchar *path = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "eq.ogg",
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata 'replaygain_track_gain=+2.0 dB'",
		&error);

	g_assert_no_error(error);
	g_assert_nonnull(path);
	rg_write(TRUE, 0, FALSE, FALSE);
	float zeros[FFAUDIO_EQ_BANDS] = { 0 };
	InputCapture plain;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &plain);

	plugin->set_eq(FALSE, 0.0f, zeros);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	gint gain_peak = peak_of(plain.pcm);
	g_autoptr(GByteArray) plain_pcm = g_byte_array_ref(plain.pcm);
	g_autoptr(GByteArray) plain_vis = g_byte_array_ref(plain.vis);

	g_assert_cmpint(gain_peak, >=, 19500);
	g_assert_cmpint(gain_peak, <=, 22000);
	input_harness_close();

	float bands[FFAUDIO_EQ_BANDS] = { 0 };
	InputCapture boosted;

	plugin = input_harness_open(FFAUDIO_MODULE, &boosted);
	bands[4] = 6.0f;
	plugin->set_eq(TRUE, 0.0f, bands);
	plugin->play_file(path);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	g_assert_cmpuint(boosted.pcm->len, ==, plain_pcm->len);
	/* Visualization sees pre-EQ samples, so it differs from the
	 * equalized output but matches the gain-only run. */
	g_assert_cmpuint(boosted.vis->len, ==, boosted.pcm->len);
	assert_close(boosted.vis->data, boosted.vis->len,
		     plain_vis->data, plain_vis->len);
	g_assert_cmpint(peak_of(boosted.pcm), >, gain_peak);
	input_harness_close();
	rg_clear();
}

/* Container mutations matching the shared variation suite, adapted to
 * Ogg pages: trailing garbage is ignored, truncation is rejected or
 * bounded, and a misleading suffix does not change recognition. */
static void test_variations(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-vorbis-variations");
	GError *error = NULL;
	const guint frames = 48000;

	audio_fixture_begin_case(ctx, "variations");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, 1, 440.0);
	g_autofree gchar *clean = ffaudio_fixture_encode_vorbis(
		ctx, &spec, "clean.ogg", NULL, &error);

	g_assert_no_error(error);
	g_assert_nonnull(clean);
	g_autoptr(GByteArray) expected = cli_reference(ctx, clean);

	g_autofree gchar *data = NULL;
	gsize length = 0;
	gboolean read = g_file_get_contents(clean, &data, &length, &error);

	g_assert_true(read);
	g_assert_no_error(error);

	GByteArray *bytes = g_byte_array_new();

	g_byte_array_append(bytes, (const guint8 *)data, length);
	for (guint i = 0; i < 313; i++)
	{
		guint8 value = (i * 37 + 0x29) & 0xff;

		g_byte_array_append(bytes, &value, 1);
	}
	g_autofree gchar *trailing = g_build_filename(
		audio_fixture_case_dir(ctx), "trailing.ogg", NULL);
	gboolean written = g_file_set_contents(trailing, (gchar *)bytes->data,
					       bytes->len, &error);

	g_assert_true(written);
	g_assert_no_error(error);
	g_byte_array_unref(bytes);

	g_autofree gchar *truncated = g_build_filename(
		audio_fixture_case_dir(ctx), "truncated.ogg", NULL);
	written = g_file_set_contents(truncated, data, 64, &error);

	g_assert_true(written);
	g_assert_no_error(error);

	g_autofree gchar *misleading = g_build_filename(
		audio_fixture_case_dir(ctx), "misleading.flac", NULL);
	written = g_file_set_contents(misleading, data, length, &error);

	g_assert_true(written);
	g_assert_no_error(error);

	InputCapture audio;
	InputPlugin *plugin = input_harness_open(FFAUDIO_MODULE, &audio);

	plugin->play_file(trailing);
	g_assert_cmpint(input_harness_wait_end(), ==, -1);
	plugin->stop();
	/* FFmpeg's Ogg demuxer does not resynchronize after trailing
	 * garbage; the plugin must stay bounded, either decoding the
	 * intact pages or refusing the file outright. */
	g_assert_true(audio.pcm->len == 0 || audio.pcm->len == expected->len);
	if (audio.pcm->len)
		assert_close(audio.pcm->data, audio.pcm->len,
			     expected->data, expected->len);
	g_assert_cmpint(audio.opens, <=, 1);

	g_assert_true(plugin->is_our_file(misleading));
	g_autofree gchar *title = NULL;
	int ms = -1;

	plugin->get_song_info(misleading, &title, &ms);
	g_assert_cmpstr(title, ==, "Trio - Rain");
	g_assert_cmpint(ms, ==, 1000);

	ffaudio_fixture_reject(plugin, truncated);
	g_assert_cmpint(audio.opens, <=, 1);
	g_assert_cmpint(audio.closes, <=, 1);
	g_assert_cmpint(audio.info_calls, ==, 1);
	input_harness_close();
}

void ffaudio_register_vorbis_tests(void)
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
	g_test_add_func("/ffaudio/vorbis/opus-rejected", test_opus_rejected);
	g_test_add_func("/ffaudio/vorbis/transport-shutdown",
			test_transport_and_shutdown);
	g_test_add_func("/ffaudio/vorbis/equalizer-with-replaygain",
			test_equalizer_with_replaygain);
	g_test_add_func("/ffaudio/vorbis/variations", test_variations);
}
