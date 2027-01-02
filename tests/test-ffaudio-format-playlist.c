#include <glib/gstdio.h>
#include "ffaudio-format-playlist-host.h"
#include "test-ffaudio-fixture.h"

#define FORMAT_PLAYLIST_RATE 48000
#define FORMAT_PLAYLIST_FRAMES 4800

/* One row per fixture entry; lengths mirror the limits fields of
 * tests/test-ffaudio-policy-expected.c at 4800 frames = 100 ms.
 * Header-duration formats report exact metadata; the mp3/mp2 and
 * WMA families carry the documented duration_slack_ms 50. */
typedef struct
{
	const char *codec;
	const char *demuxer;
	const char *title;
	gint length_ms;
	gint length_slack_ms;
	guint clip_frames;
} FormatPlaylistExpectation;

/* Byte-writer rows carry the fixed fixture tag ("Rain"); musepack
 * pads to whole 1152-sample frames, Layer I clips 13 x 384 frames. */
static const FormatPlaylistExpectation format_playlist[] = {
	{ .codec = "pcm_u8", .demuxer = "wav",
	  .title = "Format Playlist - pcm_u8", .length_ms = 100 },
	{ .codec = "pcm_s16le", .demuxer = "wav",
	  .title = "Format Playlist - pcm_s16le", .length_ms = 100 },
	{ .codec = "pcm_s24le", .demuxer = "wav",
	  .title = "Format Playlist - pcm_s24le", .length_ms = 100 },
	{ .codec = "pcm_s32le", .demuxer = "wav",
	  .title = "Format Playlist - pcm_s32le", .length_ms = 100 },
	{ .codec = "pcm_f32le", .demuxer = "wav",
	  .title = "Format Playlist - pcm_f32le", .length_ms = 100 },
	{ .codec = "pcm_f64le", .demuxer = "wav",
	  .title = "Format Playlist - pcm_f64le", .length_ms = 100 },
	{ .codec = "pcm_alaw", .demuxer = "wav",
	  .title = "Format Playlist - pcm_alaw - wav", .length_ms = 100 },
	{ .codec = "pcm_mulaw", .demuxer = "wav",
	  .title = "Format Playlist - pcm_mulaw - wav", .length_ms = 100 },
	{ .codec = "flac", .demuxer = "flac",
	  .title = "Format Playlist - flac", .length_ms = 100 },
	{ .codec = "mp3", .demuxer = "mp3",
	  .title = "Format Playlist - mp3 - mp3", .length_ms = 100,
	  .length_slack_ms = 50 },
	{ .codec = "vorbis", .demuxer = "ogg",
	  .title = "Format Playlist - vorbis", .length_ms = 100 },
	{ .codec = "opus", .demuxer = "ogg",
	  .title = "Format Playlist - opus", .length_ms = 100 },
	{ .codec = "aac", .demuxer = "mov",
	  .title = "Format Playlist - aac - mov", .length_ms = 100 },
	{ .codec = "alac", .demuxer = "mov",
	  .title = "Format Playlist - alac", .length_ms = 100 },
	{ .codec = "aac", .demuxer = "aac",
	  .title = "Format Playlist - aac - aac", .length_ms = -1 },
	{ .codec = "mp2", .demuxer = "wav",
	  .title = "Format Playlist - mp2", .length_ms = 100,
	  .length_slack_ms = 50 },
	{ .codec = "mp3", .demuxer = "wav",
	  .title = "Format Playlist - mp3 - wav", .length_ms = 100,
	  .length_slack_ms = 50 },
	{ .codec = "mp2", .demuxer = "mp3", .title = "Rain",
	  .length_ms = 100, .length_slack_ms = 50 },
	{ .codec = "mp1", .demuxer = "mp3", .title = "Rain",
	  .length_ms = 104, .clip_frames = 4992 },
	{ .codec = "pcm_s8", .demuxer = "aiff",
	  .title = "Format Playlist - pcm_s8", .length_ms = 100 },
	{ .codec = "pcm_s16be", .demuxer = "aiff",
	  .title = "Format Playlist - pcm_s16be", .length_ms = 100 },
	{ .codec = "pcm_s24be", .demuxer = "aiff",
	  .title = "Format Playlist - pcm_s24be", .length_ms = 100 },
	{ .codec = "pcm_s32be", .demuxer = "aiff",
	  .title = "Format Playlist - pcm_s32be", .length_ms = 100 },
	{ .codec = "pcm_f32be", .demuxer = "aiff",
	  .title = "Format Playlist - pcm_f32be", .length_ms = 100 },
	{ .codec = "pcm_f64be", .demuxer = "aiff",
	  .title = "Format Playlist - pcm_f64be", .length_ms = 100 },
	{ .codec = "pcm_alaw", .demuxer = "aiff",
	  .title = "Format Playlist - pcm_alaw - aiff", .length_ms = 100 },
	{ .codec = "pcm_mulaw", .demuxer = "aiff",
	  .title = "Format Playlist - pcm_mulaw - aiff", .length_ms = 100 },
	{ .codec = "wavpack", .demuxer = "wv",
	  .title = "Format Playlist - wavpack", .length_ms = 100 },
	{ .codec = "musepack7", .demuxer = "mpc", .title = "Rain",
	  .length_ms = 120, .length_slack_ms = 10 },
	{ .codec = "musepack8", .demuxer = "mpc8", .title = "Rain",
	  .length_ms = 120, .length_slack_ms = 10 },
	{ .codec = "ape", .demuxer = "ape", .title = "Rain",
	  .length_ms = 100 },
	{ .codec = "ac3", .demuxer = "ac3",
	  .title = NULL, .length_ms = -1 },
	{ .codec = "eac3", .demuxer = "eac3",
	  .title = NULL, .length_ms = -1 },
	{ .codec = "wmav1", .demuxer = "asf",
	  .title = "Format Playlist - wmav1", .length_ms = 100,
	  .length_slack_ms = 50 },
	{ .codec = "wmav2", .demuxer = "asf",
	  .title = "Format Playlist - wmav2", .length_ms = 100,
	  .length_slack_ms = 50 },
};

static const guint format_playlist_count =
	G_N_ELEMENTS(format_playlist);

static const FormatPlaylistExpectation *format_playlist_expect(
	const FfAudioFixtureFormat *format)
{
	for (guint i = 0; i < format_playlist_count; i++)
	{
		const FormatPlaylistExpectation *row =
			&format_playlist[i];

		if (!g_strcmp0(row->codec, format->codec) &&
		    !g_strcmp0(row->demuxer, format->demuxer))
			return row;
	}
	return NULL;
}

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
	for (guint i = 0; i < ffaudio_fixture_format_count; i++)
	{
		const FfAudioFixtureFormat *format =
			&ffaudio_fixture_formats[i];
		const FormatPlaylistExpectation *expected =
			format_playlist_expect(format);
		GError *error = NULL;
		guint channels, frames;
		AudioFixturePcm spec;
		g_autofree gchar *name = g_strdup_printf("fp-%02u.%s",
							 i + 1,
							 format->extension);
		g_autofree gchar *tags;
		g_autofree gchar *path;

		if (!expected)
			g_error("no FormatPlaylistExpectation row for %s/%s",
				format->codec, format->demuxer);
		channels = format->channels ? format->channels : 1;
		frames = expected->clip_frames ? expected->clip_frames :
			 FORMAT_PLAYLIST_FRAMES;
		spec = audio_fixture_tone_clip(FORMAT_PLAYLIST_RATE, frames,
					       channels, 440.0);
		tags = expected->title ?
			g_strdup_printf("-metadata title='%s'",
					expected->title) : NULL;
		path = ffaudio_fixture_generate(format, ctx, &spec, channels,
						name, tags, &error);
		g_assert_no_error(error);
		g_assert_nonnull(path);
		add_entry(path);
	}
	for (guint i = 0; i < ffaudio_fixture_format_count; i++)
	{
		playlist_read_info(i);
		assert_entry_info(format_playlist_expect(
					  &ffaudio_fixture_formats[i]),
				  playlist_entry_at(i));
	}
	playlist_play();
	for (guint i = 0; i < ffaudio_fixture_format_count; i++)
	{
		g_assert_true(pump_until(i, i + 1, FALSE));
		g_assert_cmpint(advances, ==, i);
	}
	g_assert_true(pump_until(-1, -1, TRUE));
	/* One EOF per entry, each carrying decoded audio: the host
	 * snapshots writes at EOF, before the next open resets them. */
	g_assert_cmpint(host_eof_count(), ==,
			(gint) ffaudio_fixture_format_count);
	for (guint i = 0; i < ffaudio_fixture_format_count; i++)
		g_assert_cmpint(host_eof_writes(i), >, 0);
	g_assert_cmpint(advances, ==, ffaudio_fixture_format_count - 1);
	g_assert_cmpint(clears, ==, 1);
	g_assert_cmpuint(capture.opens, ==, ffaudio_fixture_format_count);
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
