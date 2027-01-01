#include <glib/gstdio.h>
#include <math.h>
#include <string.h>
#include "audio-fixture.h"
#include "Input/replaygain-tags.h"
#include "Input/vorbis/vcedit.h"

void vorbis_register_probe_tests(void);

static gchar *encode_vorbis(AudioFixtureContext *ctx, const char *name,
			    const char *tags, GError **error)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 12000, 1, 440.0);

	return audio_fixture_encode_custom(ctx, &spec, name, "libvorbis",
					   "-c:a libvorbis -f ogg", tags,
					   error);
}

static vcedit_state *open_comments(const char *path, FILE **stream)
{
	vcedit_state *state = vcedit_new_state();

	*stream = fopen(path, "rb");
	g_assert_nonnull(*stream);
	g_assert_cmpint(vcedit_open(state, *stream), ==, 0);
	return state;
}

static void write_comments(vcedit_state *state, FILE *input,
			   const char *path)
{
	FILE *output = fopen(path, "wb");

	g_assert_nonnull(output);
	g_assert_cmpint(vcedit_write(state, output), ==, 0);
	int output_rc = fclose(output);
	int input_rc = fclose(input);

	g_assert_cmpint(output_rc, ==, 0);
	g_assert_cmpint(input_rc, ==, 0);
	vcedit_clear(state);
}

static gchar *read_tag(const char *path, const char *tag, int *count)
{
	FILE *stream = NULL;
	vcedit_state *state = open_comments(path, &stream);
	vorbis_comment *vc = vcedit_comments(state);
	const char *value = vorbis_comment_query(vc, (char *)tag, 0);
	gchar *copy = g_strdup(value);

	if (count)
		*count = vorbis_comment_query_count(vc, (char *)tag);
	vcedit_clear(state);
	fclose(stream);
	return copy;
}

static gchar *read_vendor(const char *path)
{
	FILE *stream = NULL;
	vcedit_state *state = open_comments(path, &stream);
	gchar *vendor = g_strdup(vcedit_comments(state)->vendor);

	vcedit_clear(state);
	fclose(stream);
	return vendor;
}

static int comment_count(const char *path)
{
	FILE *stream = NULL;
	vcedit_state *state = open_comments(path, &stream);
	int count = vcedit_comments(state)->comments;

	vcedit_clear(state);
	fclose(stream);
	return count;
}

static void assert_pcm_equal(AudioFixtureContext *ctx, const char *first,
			     const char *second)
{
	GError *error = NULL;
	AudioFixtureDecoded before = { 0 }, after = { 0 };

	g_assert_true(audio_fixture_decode(ctx, first, &before, &error));
	g_assert_no_error(error);
	g_assert_true(audio_fixture_decode(ctx, second, &after, &error));
	g_assert_no_error(error);
	g_assert_cmpuint(before.frames, ==, after.frames);
	g_assert_cmpint(before.sample_rate, ==, after.sample_rate);
	g_assert_cmpint(before.channels, ==, after.channels);
	g_assert_cmpuint(before.pcm->len, ==, after.pcm->len);
	g_assert_cmpmem(before.pcm->data, before.pcm->len,
			after.pcm->data, after.pcm->len);
	audio_fixture_decoded_clear(&before);
	audio_fixture_decoded_clear(&after);
}

static void test_roundtrip_unicode(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("vorbis-comments-roundtrip");
	GError *error = NULL;
	g_autofree gchar *title = g_shell_quote("title=Pluie d'été 雨");
	g_autofree gchar *artist = g_shell_quote("artist=Ångström");
	g_autofree gchar *album = g_shell_quote("album=Привет");
	g_autofree gchar *comment = g_shell_quote("comment=emoji 🎵");
	g_autofree gchar *tags = g_strdup_printf(
		"-metadata %s -metadata %s -metadata %s -metadata %s "
		"-metadata 'custom=keep me' "
		"-metadata 'replaygain_track_gain=+6.00 dB' "
		"-metadata 'replaygain_track_peak=0.600000'",
		title, artist, album, comment);

	audio_fixture_begin_case(ctx, "roundtrip");
	g_autofree gchar *source = encode_vorbis(ctx, "source.ogg", tags,
						 &error);
	g_autofree gchar *edited = g_build_filename(
		audio_fixture_case_dir(ctx), "edited.ogg", NULL);
	FILE *stream = NULL;
	vcedit_state *state = open_comments(source, &stream);
	vorbis_comment *vc = vcedit_comments(state);

	g_assert_true(vcedit_set_comment(vc, "title",
					 "Pluie d'été 🌧"));
	g_assert_true(vcedit_set_comment(vc, "custom_note", "αβγ"));
	g_assert_true(vcedit_set_comment(vc, "comment", "Live ü"));
	g_assert_true(vcedit_set_comment(vc, "replaygain_album_gain", "-3.25 dB"));
	write_comments(state, stream, edited);

	g_autofree gchar *vendor_before = read_vendor(source);
	g_autofree gchar *vendor_after = read_vendor(edited);

	g_assert_cmpstr(vendor_after, ==, vendor_before);
	g_autofree gchar *title_after = read_tag(edited, "title", NULL);
	g_autofree gchar *artist_after = read_tag(edited, "artist", NULL);
	g_autofree gchar *album_after = read_tag(edited, "album", NULL);
	g_autofree gchar *comment_after = read_tag(edited, "description", NULL);
	g_autofree gchar *comment_key_after = read_tag(edited, "comment", NULL);
	g_autofree gchar *custom_after = read_tag(edited, "custom", NULL);
	g_autofree gchar *note_after = read_tag(edited, "custom_note", NULL);
	g_autofree gchar *gain_after = read_tag(edited,
					       "replaygain_track_gain", NULL);
	g_autofree gchar *album_gain_after = read_tag(
		edited, "replaygain_album_gain", NULL);
	g_autofree gchar *peak_after = read_tag(edited,
					       "replaygain_track_peak", NULL);

	g_assert_cmpstr(title_after, ==, "Pluie d'été 🌧");
	g_assert_cmpstr(artist_after, ==, "Ångström");
	g_assert_cmpstr(album_after, ==, "Привет");
	g_assert_cmpstr(comment_after, ==, "emoji 🎵");
	g_assert_cmpstr(comment_key_after, ==, "Live ü");
	g_assert_cmpstr(custom_after, ==, "keep me");
	g_assert_cmpstr(note_after, ==, "αβγ");
	g_assert_cmpstr(gain_after, ==, "+6.00 dB");
	g_assert_cmpstr(album_gain_after, ==, "-3.25 dB");
	g_assert_cmpstr(peak_after, ==, "0.600000");
	g_assert_true(vcedit_gain_valid(gain_after));
	g_assert_true(vcedit_gain_valid(album_gain_after));
	g_assert_true(vcedit_peak_valid(peak_after));
	g_autofree gchar *composer_after = read_tag(edited, "composer", NULL);
	g_assert_cmpstr(composer_after, ==, NULL);
}

static void test_remove_fields(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("vorbis-comments-remove");
	GError *error = NULL;
	const char *tags =
		"-metadata 'title=Rain' -metadata 'artist=Trio' "
		"-metadata 'album=Weather' -metadata 'genre=Jazz' "
		"-metadata 'date=2025-05-01' -metadata 'custom=keep me'";

	audio_fixture_begin_case(ctx, "remove");
	g_autofree gchar *source = encode_vorbis(ctx, "source.ogg", tags,
						 &error);
	g_autofree gchar *edited = g_build_filename(
		audio_fixture_case_dir(ctx), "edited.ogg", NULL);
	FILE *stream = NULL;
	vcedit_state *state = open_comments(source, &stream);
	vorbis_comment *vc = vcedit_comments(state);

	g_assert_true(vcedit_set_comment(vc, "title", ""));
	g_assert_true(vcedit_remove_comment(vc, "artist"));
	vorbis_comment_add(vc, "artist=Second");
	g_assert_true(vcedit_remove_comment(vc, "artist"));
	g_assert_true(vcedit_set_comment(vc, "album", NULL));
	vorbis_comment_add(vc, "genre=Rock");
	g_assert_true(vcedit_set_comment(vc, "genre", "Pop"));
	g_assert_false(vcedit_set_comment(vc, "bad=tag", "x"));
	write_comments(state, stream, edited);

	int count = -1;
	g_autofree gchar *title = read_tag(edited, "title", &count);

	g_assert_null(title);
	g_assert_cmpint(count, ==, 0);
	g_autofree gchar *artist = read_tag(edited, "artist", &count);

	g_assert_null(artist);
	g_assert_cmpint(count, ==, 0);
	g_autofree gchar *album = read_tag(edited, "album", &count);

	g_assert_null(album);
	g_autofree gchar *genre = read_tag(edited, "genre", &count);

	g_assert_cmpstr(genre, ==, "Pop");
	g_assert_cmpint(count, ==, 1);
	g_autofree gchar *date = read_tag(edited, "date", NULL);
	g_autofree gchar *custom = read_tag(edited, "custom", NULL);

	g_assert_cmpstr(date, ==, "2025-05-01");
	g_assert_cmpstr(custom, ==, "keep me");
}

static void test_remove_all(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("vorbis-comments-remove-all");
	GError *error = NULL;
	const char *tags =
		"-metadata 'title=Rain' -metadata 'artist=Trio' "
		"-metadata 'album=Weather'";

	audio_fixture_begin_case(ctx, "remove-all");
	g_autofree gchar *source = encode_vorbis(ctx, "source.ogg", tags,
						 &error);
	g_autofree gchar *edited = g_build_filename(
		audio_fixture_case_dir(ctx), "cleared.ogg", NULL);
	FILE *stream = NULL;
	vcedit_state *state = open_comments(source, &stream);

	vcedit_remove_all_comments(vcedit_comments(state));
	write_comments(state, stream, edited);

	g_autofree gchar *vendor_before = read_vendor(source);
	g_autofree gchar *vendor_after = read_vendor(edited);

	g_assert_cmpint(comment_count(edited), ==, 0);
	g_assert_cmpstr(vendor_after, ==, vendor_before);
	g_autofree gchar *title_removed = read_tag(edited, "title", NULL);
	g_autofree gchar *artist_removed = read_tag(edited, "artist", NULL);
	g_autofree gchar *album_removed = read_tag(edited, "album", NULL);
	g_assert_null(title_removed);
	g_assert_null(artist_removed);
	g_assert_null(album_removed);
	assert_pcm_equal(ctx, source, edited);
}

static void test_preserve_audio(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("vorbis-comments-audio");
	GError *error = NULL;
	const char *tags =
		"-metadata 'title=Rain' -metadata 'artist=Trio' "
		"-metadata 'replaygain_track_gain=+6.00 dB'";

	audio_fixture_begin_case(ctx, "audio");
	g_autofree gchar *source = encode_vorbis(ctx, "source.ogg", tags,
						 &error);
	g_autofree gchar *edited = g_build_filename(
		audio_fixture_case_dir(ctx), "edited.ogg", NULL);
	FILE *stream = NULL;
	vcedit_state *state = open_comments(source, &stream);
	vorbis_comment *vc = vcedit_comments(state);

	g_assert_true(vcedit_set_comment(vc, "title", "Pluie 雨"));
	g_assert_true(vcedit_set_comment(vc, "comment",
					 "longer replacement comment with Unicode αβγ"));
	g_assert_true(vcedit_set_comment(vc, "replaygain_track_peak", "0.6"));
	write_comments(state, stream, edited);
	assert_pcm_equal(ctx, source, edited);
}

static void test_replaygain_validation(void)
{
	gdouble value = 0.0;

	g_assert_true(replaygain_parse_gain("+6.00 dB", &value));
	g_assert_cmpfloat(fabs(value - 6.0), <, 1e-9);
	g_assert_true(replaygain_parse_gain(" -3.5db ", &value));
	g_assert_cmpfloat(fabs(value + 3.5), <, 1e-9);
	g_assert_true(replaygain_parse_gain("0", &value));
	g_assert_false(replaygain_parse_gain("", NULL));
	g_assert_false(replaygain_parse_gain("bogus", NULL));
	g_assert_false(replaygain_parse_gain("6 dB extra", NULL));
	g_assert_false(replaygain_parse_gain("nan", NULL));
	g_assert_false(replaygain_parse_gain("inf", NULL));

	g_assert_true(replaygain_parse_peak("0.6", &value));
	g_assert_cmpfloat(fabs(value - 0.6), <, 1e-9);
	g_assert_true(replaygain_parse_peak(" 1.0 ", &value));
	g_assert_false(replaygain_parse_peak("", NULL));
	g_assert_false(replaygain_parse_peak("0", NULL));
	g_assert_false(replaygain_parse_peak("-0.1", NULL));
	g_assert_false(replaygain_parse_peak("nan", NULL));
	g_assert_false(replaygain_parse_peak("inf", NULL));
	g_assert_false(replaygain_parse_peak("0.6 dB", NULL));
	g_assert_false(replaygain_parse_peak("bogus", NULL));

	g_assert_true(vcedit_gain_valid("+6.00 dB"));
	g_assert_false(vcedit_gain_valid("bogus"));
	g_assert_true(vcedit_peak_valid("0.6"));
	g_assert_false(vcedit_peak_valid("0"));
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, G_TEST_OPTION_ISOLATE_DIRS, NULL);
	g_test_add_func("/vorbis-comments/roundtrip-unicode",
			test_roundtrip_unicode);
	g_test_add_func("/vorbis-comments/remove-fields", test_remove_fields);
	g_test_add_func("/vorbis-comments/remove-all", test_remove_all);
	g_test_add_func("/vorbis-comments/preserve-audio",
			test_preserve_audio);
	g_test_add_func("/vorbis-comments/replaygain-validation",
			test_replaygain_validation);
	vorbis_register_probe_tests();
	return g_test_run();
}
