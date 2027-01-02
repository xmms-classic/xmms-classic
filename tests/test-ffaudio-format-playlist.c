#include <glib/gstdio.h>
#include "ffaudio-format-playlist-host.h"
#include "test-ffaudio-fixture.h"

/*
 * Per-entry expectations keyed by the fixture table's codec/demuxer;
 * titles follow the generator paths (tag title, filename fallback),
 * lengths mirror tests/test-ffaudio-policy-expected.c limits.
 */
typedef struct
{
	const char *codec;
	const char *demuxer;
	const char *title;
	gint length_ms;
	gint length_slack_ms;
} FormatPlaylistExpectation;

static const FormatPlaylistExpectation format_playlist_starter[] = {
	{ .codec = "pcm_s16le", .demuxer = "wav",
	  .title = "Format Playlist - pcm_s16le", .length_ms = 100 },
	{ .codec = "flac", .demuxer = "flac",
	  .title = "Format Playlist - flac", .length_ms = 100 },
	{ .codec = "mp3", .demuxer = "mp3",
	  .title = "Format Playlist - mp3", .length_ms = 100,
	  .length_slack_ms = 50 },
	{ .codec = "aac", .demuxer = "aac",
	  .title = "Format Playlist - aac", .length_ms = -1 },
	{ .codec = "ac3", .demuxer = "ac3",
	  .title = NULL, .length_ms = -1 },
};

static const guint format_playlist_starter_count =
	G_N_ELEMENTS(format_playlist_starter);

static void assert_entry_info(const FormatPlaylistExpectation *expected,
			      PlaylistEntry *entry)
{
	g_assert_nonnull(entry->title);
	if (expected->title)
	{
		g_assert_cmpstr(entry->title, ==, expected->title);
	}
	else
	{
		g_autofree gchar *fallback =
			g_path_get_basename(entry->filename);

		g_assert_cmpstr(entry->title, ==, fallback);
	}
	if (expected->length_ms < 0)
		g_assert_cmpint(entry->length, ==, -1);
	else if (expected->length_slack_ms)
		g_assert_cmpint(ABS(entry->length - expected->length_ms),
				<=, expected->length_slack_ms);
	else
		g_assert_cmpint(entry->length, ==, expected->length_ms);
}

static void test_multi_format_advance(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("ffaudio-format-playlist");
	InputPlugin *plugin;

	setup_host(&plugin);
	for (guint i = 0; i < format_playlist_starter_count; i++)
	{
		const FormatPlaylistExpectation *expected =
			&format_playlist_starter[i];
		const FfAudioFixtureFormat *format =
			ffaudio_fixture_format(expected->codec,
					       expected->demuxer);
		GError *error = NULL;
		guint channels = format->channels ? format->channels : 1;
		AudioFixturePcm spec = audio_fixture_tone_clip(
			48000, 4800, channels, 440.0);
		g_autofree gchar *name = g_strdup_printf("fp-%02u.%s", i + 1,
							 format->extension);
		g_autofree gchar *tags = g_strdup_printf(
			"-metadata title='Format Playlist - %s'",
			expected->codec);

		g_assert_nonnull(format);
		g_autofree gchar *path = ffaudio_fixture_generate(
			format, ctx, &spec, channels, name, tags, &error);
		g_assert_no_error(error);
		g_assert_nonnull(path);
		add_entry(path);
	}
	for (guint i = 0; i < format_playlist_starter_count; i++)
	{
		playlist_read_info(i);
		assert_entry_info(&format_playlist_starter[i],
				  playlist_entry_at(i));
	}
	playlist_play();
	for (guint i = 1; i < format_playlist_starter_count; i++)
	{
		g_assert_true(pump_until(i, i + 1, FALSE));
		g_assert_cmpint(advances, ==, i);
	}
	g_assert_true(pump_until(-1, -1, TRUE));
	g_assert_cmpint(advances, ==, format_playlist_starter_count - 1);
	g_assert_cmpint(clears, ==, 1);
	g_assert_cmpuint(capture.opens, ==, format_playlist_starter_count);
	g_assert_cmpuint(capture.pcm->len, >, 0);
	teardown_host(plugin);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/ffaudio/format-playlist/multi-format-advance",
			test_multi_format_advance);
	return g_test_run();
}
