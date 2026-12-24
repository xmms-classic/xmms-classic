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
	"-metadata date=2025-04-12 -metadata genre=Jazz -metadata comment=Live";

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
