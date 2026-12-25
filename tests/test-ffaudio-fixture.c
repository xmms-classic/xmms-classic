#include <glib/gstdio.h>
#include <libxmms/configfile.h>
#include "test-ffaudio-fixture.h"

static const char flac_options[] = "-c:a flac -f flac";

const FfAudioFixtureFormat ffaudio_fixture_formats[] = {
	{ .codec = "pcm_u8", .demuxer = "wav", .extension = "wav",
	  .options = "-c:a pcm_u8 -f wav" },
	{ .codec = "pcm_s16le", .demuxer = "wav", .extension = "wav",
	  .options = "-c:a pcm_s16le -f wav" },
	{ .codec = "pcm_s24le", .demuxer = "wav", .extension = "wav",
	  .options = "-c:a pcm_s24le -f wav" },
	{ .codec = "pcm_s32le", .demuxer = "wav", .extension = "wav",
	  .options = "-c:a pcm_s32le -f wav" },
	{ .codec = "pcm_f32le", .demuxer = "wav", .extension = "wav",
	  .options = "-c:a pcm_f32le -f wav" },
	{ .codec = "pcm_f64le", .demuxer = "wav", .extension = "wav",
	  .options = "-c:a pcm_f64le -f wav" },
	{ .codec = "pcm_alaw", .demuxer = "wav", .extension = "wav",
	  .options = "-c:a pcm_alaw -f wav" },
	{ .codec = "pcm_mulaw", .demuxer = "wav", .extension = "wav",
	  .options = "-c:a pcm_mulaw -f wav" },
	{ .codec = "flac", .demuxer = "flac", .extension = "flac",
	  .options = flac_options },
	{ .codec = "mp3", .demuxer = "mp3", .extension = "mp3",
	  .options = "-c:a libmp3lame -f mp3", .encoder = "libmp3lame" },
	{ .codec = "vorbis", .demuxer = "ogg", .extension = "ogg",
	  .options = "-c:a libvorbis -f ogg", .encoder = "libvorbis" },
	{ .codec = "aac", .demuxer = "mov", .extension = "m4a",
	  .options = "-c:a aac -f ipod", .encoder = "aac" },
	{ .codec = "alac", .demuxer = "mov", .extension = "m4a",
	  .options = "-c:a alac -f ipod", .encoder = "alac" },
	{ .codec = "aac", .demuxer = "aac", .extension = "aac",
	  .options = "-c:a aac -write_id3v2 1 -f adts", .encoder = "aac" },
};

const guint ffaudio_fixture_format_count =
	G_N_ELEMENTS(ffaudio_fixture_formats);

const FfAudioFixtureFormat *ffaudio_fixture_format(const char *codec,
						   const char *demuxer)
{
	for (guint i = 0; i < ffaudio_fixture_format_count; i++)
		if (!g_strcmp0(ffaudio_fixture_formats[i].codec, codec) &&
		    !g_strcmp0(ffaudio_fixture_formats[i].demuxer, demuxer))
			return &ffaudio_fixture_formats[i];
	return NULL;
}

static const char mp3_options[] = "-c:a libmp3lame -f mp3";

gchar *ffaudio_fixture_encode_vorbis(AudioFixtureContext *ctx,
				     const AudioFixturePcm *spec,
				     const char *name, const char *tags,
				     GError **error)
{
	return audio_fixture_encode_custom(ctx, spec, name, "libvorbis",
					   "-c:a libvorbis -f ogg",
					   tags ? tags : ffaudio_fixture_tags,
					   error);
}

gchar *ffaudio_fixture_encode_mp3(AudioFixtureContext *ctx,
				  const AudioFixturePcm *spec, const char *name,
				  const char *tags, GError **error)
{
	return audio_fixture_encode_custom(ctx, spec, name, "libmp3lame",
					   mp3_options,
					   tags ? tags : ffaudio_fixture_tags,
					   error);
}
const char *const ffaudio_fixture_tags =
	"-metadata artist=Trio -metadata title=Rain "
	"-metadata album=Weather -metadata track=3 -metadata date=2025";
const char *const ffaudio_fixture_flac_tags =
	"-metadata artist=Trio -metadata title=Rain "
	"-metadata album=Weather -metadata track=3 "
	"-metadata date=2025-04-12 -metadata genre=Jazz -metadata comment=Live "
	"-metadata 'album_artist=Weather People' -metadata disc=2/3 "
	"-metadata 'composer=Frédéric Chopin'";

gchar *ffaudio_fixture_encode_clip(AudioFixtureContext *ctx, guint frames,
				   guint channels, const char *name,
				   const char *extra, GError **error)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, channels,
						       440.0);
	gchar *path = audio_fixture_encode_verified(
		ctx, &spec, AUDIO_FIXTURE_FORMAT_WAV_PCM_S16LE, name,
		extra ? extra : ffaudio_fixture_tags, error);

	g_assert_no_error(error ? *error : NULL);
	return path;
}

gchar *ffaudio_fixture_encode_flac(AudioFixtureContext *ctx,
				   const AudioFixturePcm *spec, const char *name,
				   const char *tags, GError **error)
{
	gchar *path = audio_fixture_encode_custom(
		ctx, spec, name, "flac", flac_options, tags, error);

	if (path && !audio_fixture_verify_clean(ctx, spec, path, TRUE, error))
	{
		g_free(path);
		return NULL;
	}
	return path;
}

void ffaudio_fixture_reject(InputPlugin *plugin, char *path)
{
	char *title = path;
	int length = 0;

	g_assert_false(plugin->is_our_file(path));
	plugin->get_song_info(path, &title, &length);
	g_assert_null(title);
	g_assert_cmpint(length, ==, -1);
	plugin->play_file(path);
	g_assert_cmpint(plugin->get_time(), ==, -1);
	plugin->stop();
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

void ffaudio_rg_write(gboolean use_replaygain, int replaygain_mode,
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

void ffaudio_rg_clear(void)
{
	g_autofree gchar *path = g_build_filename(ffaudio_vorbis_config_dir(), "config",
						  NULL);

	g_unlink(path);
}

void ffaudio_assert_close(const guint8 *actual, gsize actual_length,
			  const guint8 *expected, gsize expected_length)
{
	g_assert_cmpuint(actual_length, ==, expected_length);
	g_assert_cmpuint(actual_length % sizeof(gint16), ==, 0);
	const gint16 *a = (const gint16 *)actual;
	const gint16 *b = (const gint16 *)expected;

	for (gsize i = 0; i < actual_length / sizeof(gint16); i++)
	{
		int difference = ABS((int)a[i] - (int)b[i]);

		if (difference > 3)
		{
			g_test_message("vorbis: sample %zu differs by %d", i,
				       difference);
			g_assert_cmpint(difference, <=, 3);
		}
	}
}

int ffaudio_peak_of(const GByteArray *pcm)
{
	const gint16 *samples = (const gint16 *)pcm->data;
	int peak = 0;

	for (gsize i = 0; i < pcm->len / sizeof(gint16); i++)
		peak = MAX(peak, ABS(samples[i]));
	return peak;
}

GByteArray *ffaudio_cli_reference(AudioFixtureContext *ctx, const char *path)
{
	GError *error = NULL;
	AudioFixtureDecoded reference = { 0 };

	g_assert_true(audio_fixture_decode(ctx, path, &reference, &error));
	g_assert_no_error(error);
	return g_byte_array_new_take(reference.pcm->data, reference.pcm->len);
}
