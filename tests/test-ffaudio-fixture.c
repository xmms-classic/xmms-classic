#include "test-ffaudio-fixture.h"

static const char flac_options[] = "-c:a flac -f flac";

const FfAudioFixtureFormat ffaudio_fixture_formats[] = {
	{ "pcm_u8", "wav", "-c:a pcm_u8 -f wav" },
	{ "pcm_s16le", "wav", "-c:a pcm_s16le -f wav" },
	{ "pcm_s24le", "wav", "-c:a pcm_s24le -f wav" },
	{ "pcm_s32le", "wav", "-c:a pcm_s32le -f wav" },
	{ "pcm_f32le", "wav", "-c:a pcm_f32le -f wav" },
	{ "pcm_f64le", "wav", "-c:a pcm_f64le -f wav" },
	{ "pcm_alaw", "wav", "-c:a pcm_alaw -f wav" },
	{ "pcm_mulaw", "wav", "-c:a pcm_mulaw -f wav" },
	{ "flac", "flac", flac_options },
};

const guint ffaudio_fixture_format_count =
	G_N_ELEMENTS(ffaudio_fixture_formats);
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
