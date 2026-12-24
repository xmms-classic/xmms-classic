#include "test-ffaudio-fixture.h"

const char *const ffaudio_fixture_tags =
	"-metadata artist=Trio -metadata title=Rain "
	"-metadata album=Weather -metadata track=3 -metadata date=2025";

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

gboolean ffaudio_fixture_generation_gap(const char *codec)
{
	static const char *const gaps[] = {
		"pcm_s8", "pcm_s16be", "pcm_s24be", "pcm_s32be",
		"pcm_f32be", "pcm_f64be",
	};

	for (guint i = 0; i < G_N_ELEMENTS(gaps); i++)
		if (!g_strcmp0(codec, gaps[i]))
			return TRUE;
	return FALSE;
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
