#include "test-aac-fixture.h"

const char *const aac_fixture_tags =
	"-metadata artist=Trio -metadata title=Rain";

gchar *aac_fixture_encode_clip(AudioFixtureContext *ctx, guint frames,
			       guint channels, AudioFixtureFormat format,
			       const char *name, const char *extra,
			       GError **error)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, frames, channels,
						       440.0);
	gchar *path = audio_fixture_encode_verified(
		ctx, &spec, format, name, extra ? extra : aac_fixture_tags,
		error);

	g_assert_no_error(error ? *error : NULL);
	return path;
}

void aac_fixture_reject(InputPlugin *plugin, char *path)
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
