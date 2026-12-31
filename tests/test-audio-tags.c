#include <glib/gstdio.h>
#include <locale.h>
#include <string.h>
#include <sys/stat.h>
#include "Input/audio-tags.h"
#include "General/coverviewerxp/cvr_metadata.h"
#include "tag-fixture.h"
#include "tag-duplicate-fixture.h"

static const gchar *full_tags =
	"-metadata artist=Trio -metadata title=Rain "
	"-metadata album=Weather -metadata track=3 "
	"-metadata date=2025-04-12 -metadata genre=Jazz "
	"-metadata comment=Live -metadata 'album_artist=Sigur Rós' "
	"-metadata disc=2/3 -metadata 'composer=坂本龍一'";

static void remove_tree(const gchar *path)
{
	GDir *dir = g_dir_open(path, 0, NULL);
	const gchar *name;

	if (!dir)
	{
		g_remove(path);
		return;
	}
	while ((name = g_dir_read_name(dir)))
	{
		g_autofree gchar *child = g_build_filename(path, name, NULL);
		if (g_file_test(child, G_FILE_TEST_IS_DIR))
			remove_tree(child);
		else
			g_remove(child);
	}
	g_dir_close(dir);
	g_rmdir(path);
}

static gchar *make_fixture(const gchar *dir, const gchar *name,
			   const gchar *options, const gchar *tags)
{
	gchar *path = g_build_filename(dir, name, NULL);
	g_autofree gchar *quoted = g_shell_quote(path);
	g_autofree gchar *command = g_strdup_printf(
		"ffmpeg -nostdin -loglevel error -y -f lavfi -i sine=r=48000:d=0.5 "
		"%s %s %s", options, tags ? tags : "", quoted);
	int status = 0;
	GError *error = NULL;

	g_spawn_command_line_sync(command, NULL, NULL, &status, &error);
	g_assert_no_error(error);
	g_spawn_check_wait_status(status, &error);
	g_assert_no_error(error);
	return path;
}

static void assert_tags(const gchar *path)
{
	AudioTags tags;

	g_assert_true(audio_tags_read_local(path, &tags));
	g_assert_cmpstr(tags.artist, ==, "Trio");
	g_assert_cmpstr(tags.title, ==, "Rain");
	g_assert_cmpstr(tags.album, ==, "Weather");
	g_assert_cmpint(tags.track, ==, 3);
	g_assert_cmpint(tags.year, ==, 2025);
	g_assert_cmpstr(tags.date, ==, "2025-04-12");
	g_assert_cmpstr(tags.genre, ==, "Jazz");
	g_assert_cmpstr(tags.comment, ==, "Live");
	g_assert_cmpstr(tags.album_artist, ==, "Sigur Rós");
	g_assert_cmpint(tags.disc, ==, 2);
	g_assert_cmpstr(tags.composer, ==, "坂本龍一");
	audio_tags_clear(&tags);
	g_assert_null(tags.artist);
	g_assert_null(tags.title);
	g_assert_null(tags.album);
	g_assert_null(tags.date);
	g_assert_null(tags.genre);
	g_assert_null(tags.comment);
	g_assert_null(tags.album_artist);
	g_assert_null(tags.composer);
	g_assert_cmpint(tags.track, ==, 0);
	g_assert_cmpint(tags.disc, ==, 0);
	g_assert_cmpint(tags.year, ==, 0);
}

static void assert_ape_tags(const gchar *path)
{
	AudioTags tags;

	g_assert_true(audio_tags_read_local(path, &tags));
	g_assert_cmpstr(tags.artist, ==, "Trio");
	g_assert_cmpstr(tags.title, ==, "Rain");
	g_assert_cmpstr(tags.album, ==, "Weather");
	g_assert_cmpint(tags.track, ==, 3);
	g_assert_cmpint(tags.year, ==, 2025);
	g_assert_null(tags.album_artist);
	g_assert_null(tags.composer);
	g_assert_cmpint(tags.disc, ==, 0);
	audio_tags_clear(&tags);
}

static void assert_no_tags(const gchar *path)
{
	AudioTags tags;

	g_assert_true(audio_tags_read_local(path, &tags));
	g_assert_null(tags.artist);
	g_assert_null(tags.title);
	g_assert_null(tags.album);
	g_assert_null(tags.date);
	g_assert_null(tags.genre);
	g_assert_null(tags.comment);
	g_assert_null(tags.album_artist);
	g_assert_null(tags.composer);
	g_assert_cmpint(tags.track, ==, 0);
	g_assert_cmpint(tags.disc, ==, 0);
	g_assert_cmpint(tags.year, ==, 0);
}

static gchar *mutate_mdhd(const gchar *dir, const gchar *source,
			  const gchar *name, gboolean missing)
{
	g_autofree gchar *data = NULL;
	gsize length = 0;
	gboolean ok = g_file_get_contents(source, &data, &length, NULL);

	g_assert_true(ok);
	gsize mdhd = 0;

	for (gsize i = 4; i + 4 <= length; i++)
		if (!memcmp(data + i, "mdhd", 4))
		{
			mdhd = i;
			break;
		}
	g_assert_cmpuint(mdhd, >, 0);
	if (missing)
		memcpy(data + mdhd, "free", 4);
	else
		memset(data + mdhd + 16, 0, 4);
	gchar *path = g_build_filename(dir, name, NULL);

	ok = g_file_set_contents(path, data, length, NULL);
	g_assert_true(ok);
	return path;
}

static void test_mov_log_routing(void)
{
	gchar *dir = g_dir_make_tmp("xmms-tags-log-XXXXXX", NULL);
	g_autofree gchar *m4a = make_fixture(dir, "tagged.m4a",
		"-c:a aac -f ipod", full_tags);
	g_autofree gchar *missing = mutate_mdhd(dir, m4a, "missing.m4a", TRUE);
	g_autofree gchar *zero = mutate_mdhd(dir, m4a, "zero.m4a", FALSE);

	g_test_expect_message(NULL, G_LOG_LEVEL_DEBUG, "*timescale not set*");
	assert_tags(missing);
	g_test_assert_expected_messages();
	g_test_expect_message(NULL, G_LOG_LEVEL_DEBUG,
			      "*Invalid mdhd time scale 0*");
	assert_tags(zero);
	g_test_assert_expected_messages();
	remove_tree(dir);
	g_free(dir);
}

static void test_fixture_formats(void)
{
	gchar *dir = g_dir_make_tmp("xmms-tags-XXXXXX", NULL);
	g_autofree gchar *opus = make_fixture(dir, "tagged.opus",
		"-c:a libopus -f ogg", full_tags);
	g_autofree gchar *vorbis = make_fixture(dir, "tagged.ogg",
		"-c:a libvorbis -f ogg", full_tags);
	g_autofree gchar *flac = make_fixture(dir, "tagged.flac",
		"-c:a flac -f flac", full_tags);
	g_autofree gchar *m4a = make_fixture(dir, "tagged.m4a",
		"-c:a aac -f ipod", full_tags);
	g_autofree gchar *alac = make_fixture(dir, "tagged-alac.m4a",
		"-c:a alac -f mp4", full_tags);
	g_autofree gchar *adts = make_fixture(dir, "tagged.aac",
		"-c:a aac -write_id3v2 1 -f adts", full_tags);
	g_autofree gchar *wma = make_fixture(dir, "tagged.wma",
		"-c:a wmav2 -f asf", full_tags);
	g_autofree gchar *ape = tag_fixture_write_ape(dir, "tagged.ape", TRUE);

	g_assert_true(audio_tags_provider_available());
	assert_tags(opus);
	assert_tags(vorbis);
	assert_tags(flac);
	assert_tags(m4a);
	assert_tags(alac);
	assert_tags(adts);
	assert_tags(wma);
	assert_ape_tags(ape);
	remove_tree(dir);
	g_free(dir);
}

static void test_missing_tags(void)
{
	gchar *dir = g_dir_make_tmp("xmms-tags-missing-XXXXXX", NULL);
	g_autofree gchar *opus = make_fixture(dir, "plain.opus",
		"-c:a libopus -f ogg", NULL);
	g_autofree gchar *partial = make_fixture(dir, "partial.opus",
		"-c:a libopus -f ogg -metadata title=Only", NULL);
	g_autofree gchar *fallback = make_fixture(dir, "fallback.opus",
		"-c:a libopus -f ogg -metadata 'album_artist=Solo Artist' "
		"-metadata disc=3/4 -metadata 'composer=Solo Composer'",
		NULL);
	g_autofree gchar *ape = tag_fixture_write_ape(dir, "plain.ape", FALSE);
	AudioTags tags;

	assert_no_tags(opus);
	assert_no_tags(ape);
	g_assert_true(audio_tags_read_local(partial, &tags));
	g_assert_cmpstr(tags.title, ==, "Only");
	g_assert_null(tags.artist);
	g_assert_null(tags.album);
	g_assert_null(tags.album_artist);
	g_assert_null(tags.composer);
	g_assert_cmpint(tags.track, ==, 0);
	g_assert_cmpint(tags.disc, ==, 0);
	g_assert_cmpint(tags.year, ==, 0);
	audio_tags_clear(&tags);
	g_assert_true(audio_tags_read_local(fallback, &tags));
	g_assert_cmpstr(tags.artist, ==, "Solo Artist");
	g_assert_cmpstr(tags.album_artist, ==, "Solo Artist");
	g_assert_cmpstr(tags.composer, ==, "Solo Composer");
	g_assert_cmpint(tags.disc, ==, 3);
	audio_tags_clear(&tags);
	remove_tree(dir);
	g_free(dir);
}

static void test_malformed_and_unsupported(void)
{
	gchar *dir = g_dir_make_tmp("xmms-tags-bad-XXXXXX", NULL);
	g_autofree gchar *empty = g_build_filename(dir, "empty.opus", NULL);
	g_autofree gchar *junk = g_build_filename(dir, "junk.m4a", NULL);
	g_autofree gchar *truncated = g_build_filename(dir, "trunc.m4a", NULL);
	g_autofree gchar *wav = g_build_filename(dir, "plain.wav", NULL);
	g_autofree gchar *fifo = g_build_filename(dir, "pipe.opus", NULL);
	g_autofree gchar *m4a = make_fixture(dir, "good.m4a",
		"-c:a aac -f ipod", "-metadata title=Rain");
	g_autofree gchar *contents = NULL;
	gsize length = 0;
	AudioTags tags = { .artist = "stale", .track = 9 };
	g_autofree gchar *trunc_flac =
		g_build_filename(dir, "trunc.flac", NULL);
	g_autofree gchar *flac = make_fixture(dir, "good.flac",
		"-c:a flac -f flac", "-metadata title=Rain");
	gboolean ok;

	ok = g_file_set_contents(empty, "", 0, NULL);
	g_assert_true(ok);
	ok = g_file_set_contents(junk, "not audio at all", 16, NULL);
	g_assert_true(ok);
	ok = g_file_get_contents(m4a, &contents, &length, NULL);
	g_assert_true(ok);
	ok = g_file_set_contents(truncated, contents, MIN(length, 24), NULL);
	g_assert_true(ok);
	g_clear_pointer(&contents, g_free);
	ok = g_file_get_contents(flac, &contents, &length, NULL);
	g_assert_true(ok);
	ok = g_file_set_contents(trunc_flac, contents, MIN(length, 24), NULL);
	g_assert_true(ok);
	g_assert_cmpint(mkfifo(fifo, 0600), ==, 0);
	const guint8 wav_data[44] =
		"RIFF\xa4\x3e\0\0WAVEfmt \x10\0\0\0\x01\0\x01\0"
		"\x40\x1f\0\0\x80\x3e\0\0\x02\0\x10\0data\x80\x3e\0\0";
	ok = g_file_set_contents(wav, (const gchar *)wav_data,
				 sizeof wav_data, NULL);
	g_assert_true(ok);

	g_assert_false(audio_tags_read_local(NULL, &tags));
	g_assert_null(tags.artist);
	g_assert_false(audio_tags_read_local("", &tags));
	g_assert_false(audio_tags_read_local("/no/such/track.opus", &tags));
	g_assert_null(tags.artist);
	g_assert_false(audio_tags_read_local("https://example.invalid/a.opus",
					     &tags));
	g_assert_false(audio_tags_read_local(dir, &tags));
	g_assert_false(audio_tags_read_local(empty, &tags));
	g_assert_false(audio_tags_read_local(junk, &tags));
	g_assert_false(audio_tags_read_local(truncated, &tags));
	g_assert_false(audio_tags_read_local(trunc_flac, &tags));
	g_assert_false(audio_tags_read_local(wav, &tags));
	g_assert_false(audio_tags_read_local(fifo, &tags));
	g_assert_null(tags.artist);
	g_assert_null(tags.album_artist);
	g_assert_null(tags.composer);
	g_assert_cmpint(tags.track, ==, 0);
	g_assert_cmpint(tags.disc, ==, 0);
	remove_tree(dir);
	g_free(dir);
}

static void test_unavailable_and_coverviewerxp(void)
{
	gchar *dir = g_dir_make_tmp("xmms-tags-cvr-XXXXXX", NULL);
	g_autofree gchar *opus = make_fixture(dir, "tagged.opus",
		"-c:a libopus -f ogg", full_tags);
	g_autofree gchar *vorbis = make_fixture(dir, "tagged.ogg",
		"-c:a libvorbis -f ogg", full_tags);
	g_autofree gchar *flac = make_fixture(dir, "tagged.flac",
		"-c:a flac -f flac", full_tags);
	g_autofree gchar *m4a = make_fixture(dir, "tagged.m4a",
		"-c:a aac -f ipod", full_tags);
	g_autofree gchar *ape = tag_fixture_write_ape(dir, "tagged.ape", TRUE);
	g_autofree gchar *id3 = g_build_filename(dir, "native.mp3", NULL);
	AudioTags audio;
	CvrTrackInfo *info;

	const guint8 native[] = {
		'I', 'D', '3', 3, 0, 0, 0, 0, 0, 76,
		'T', 'I', 'T', '2', 0, 0, 0, 7, 0, 0, 3,
		'N', 'a', 't', 'i', 'v', 'e',
		'T', 'P', 'E', '1', 0, 0, 0, 4, 0, 0, 3, 'A', 'r', 't',
		'T', 'P', 'E', '2', 0, 0, 0, 6, 0, 0, 3,
		'A', 'l', 'b', 'u', 'm',
		'T', 'P', 'O', 'S', 0, 0, 0, 4, 0, 0, 3,
		'2', '/', '3',
		'T', 'C', 'O', 'M', 0, 0, 0, 5, 0, 0, 3,
		'C', 'o', 'm', 'p'
	};
	gboolean ok = g_file_set_contents(id3, (const gchar *)native,
					   sizeof native, NULL);

	g_assert_true(ok);

	g_setenv("XMMS_AUDIO_TAGS_MODULE", "/nonexistent/libxmms-audio-tags.so",
		 TRUE);
	g_assert_false(audio_tags_provider_available());
	g_assert_false(audio_tags_read_local(opus, &audio));
	g_assert_null(audio.artist);
	info = cvr_track_info_from_file(opus);
	g_assert_cmpstr(info->title, ==, "tagged");
	g_assert_null(info->artist);
	g_assert_null(info->album_artist);
	g_assert_null(info->disc);
	g_assert_null(info->composer);
	cvr_track_info_free(info);

	g_unsetenv("XMMS_AUDIO_TAGS_MODULE");
	g_assert_true(audio_tags_provider_available());
	assert_tags(opus);
	info = cvr_track_info_from_file(m4a);
	g_assert_cmpstr(info->title, ==, "Rain");
	g_assert_cmpstr(info->artist, ==, "Trio");
	g_assert_cmpstr(info->album, ==, "Weather");
	g_assert_cmpstr(info->track, ==, "3");
	g_assert_cmpstr(info->year, ==, "2025");
	g_assert_cmpstr(info->album_artist, ==, "Sigur Rós");
	g_assert_cmpstr(info->disc, ==, "2");
	g_assert_cmpstr(info->composer, ==, "坂本龍一");
	cvr_track_info_free(info);

	info = cvr_track_info_from_file(vorbis);
	g_assert_cmpstr(info->album_artist, ==, "Sigur Rós");
	g_assert_cmpstr(info->disc, ==, "2/3");
	g_assert_cmpstr(info->composer, ==, "坂本龍一");
	cvr_track_info_free(info);

	info = cvr_track_info_from_file(flac);
	g_assert_cmpstr(info->album_artist, ==, "Sigur Rós");
	g_assert_cmpstr(info->disc, ==, "2/3");
	g_assert_cmpstr(info->composer, ==, "坂本龍一");
	cvr_track_info_free(info);

	info = cvr_track_info_from_file(ape);
	g_assert_cmpstr(info->title, ==, "Rain");
	g_assert_cmpstr(info->artist, ==, "Trio");
	g_assert_cmpstr(info->album, ==, "Weather");
	g_assert_cmpstr(info->track, ==, "3");
	g_assert_cmpstr(info->year, ==, "2025");
	g_assert_null(info->album_artist);
	g_assert_null(info->disc);
	g_assert_null(info->composer);
	cvr_track_info_free(info);

	info = cvr_track_info_from_file(id3);
	g_assert_cmpstr(info->title, ==, "Native");
	g_assert_cmpstr(info->artist, ==, "Art");
	g_assert_cmpstr(info->album_artist, ==, "Album");
	g_assert_cmpstr(info->disc, ==, "2/3");
	g_assert_cmpstr(info->composer, ==, "Comp");
	cvr_track_info_free(info);
	remove_tree(dir);
	g_free(dir);
}

static void test_metadata_fields_edges(void)
{
	gchar *dir = g_dir_make_tmp("xmms-tags-fields-XXXXXX", NULL);
	static const struct {
		const gchar *metadata;
		gint disc;
	} cases[] = {
		{ "-metadata disc=0", 0 },
		{ "-metadata disc=-3", 0 },
		{ "-metadata disc=none", 0 },
		{ "-metadata disc=2147483648", 0 },
		{ "-metadata disc=+4", 4 },
		{ "-metadata disc=12tracks", 12 },
	};
	AudioTags tags;

	for (guint i = 0; i < G_N_ELEMENTS(cases); i++)
	{
		g_autofree gchar *name = g_strdup_printf("disc-%u.opus", i);
		g_autofree gchar *path = make_fixture(dir, name,
			"-c:a libopus -f ogg", cases[i].metadata);
		g_assert_true(audio_tags_read_local(path, &tags));
		g_assert_cmpint(tags.disc, ==, cases[i].disc);
		audio_tags_clear(&tags);
	}
	g_autofree gchar *base = make_fixture(dir, "base.flac",
		"-c:a flac -f flac", NULL);
	g_autofree gchar *duplicate = g_build_filename(
		dir, "duplicate.flac", NULL);
	const gchar *dups[] = {
		"ALBUMARTIST=First", "ALBUMARTIST=Second",
		"DISCNUMBER=9/12", "DISCNUMBER=3/12",
		"COMPOSER=First", "COMPOSER=Second", "COMMENT="
	};
	g_assert_true(tag_fixture_add_flac_comments(base, duplicate, dups,
		G_N_ELEMENTS(dups)));
	g_assert_true(audio_tags_read_local(duplicate, &tags));
	g_assert_cmpstr(tags.album_artist, ==, "First;Second");
	g_assert_cmpint(tags.disc, ==, 9);
	g_assert_cmpstr(tags.composer, ==, "First;Second");
	g_assert_null(tags.comment);
	audio_tags_clear(&tags);

	/* MP4 and ASF duplicates pin the reader to the value FFmpeg
	 * supplies. Duplicate atoms and descriptors are replaced, so the
	 * last value wins and other fields are untouched. */
	g_autofree gchar *m4a = make_fixture(dir, "dup-base.m4a",
		"-c:a aac -f ipod",
		"-metadata title=Alpha -metadata artist=Trio");
	g_autofree gchar *dup_m4a = tag_duplicate_mp4_item(dir, m4a,
		"dup.m4a", "\xa9" "nam", "Alpha", "Omega");
	g_assert_true(audio_tags_read_local(dup_m4a, &tags));
	g_assert_cmpstr(tags.title, ==, "Omega");
	g_assert_cmpstr(tags.artist, ==, "Trio");
	audio_tags_clear(&tags);
	g_autofree gchar *wma = make_fixture(dir, "dup-base.wma",
		"-c:a wmav2 -f asf",
		"-metadata title=Alpha -metadata album_artist=First");
	g_autofree gchar *dup_wma = tag_duplicate_asf_descriptor(dir, wma,
		"dup.wma", "Alpha", "Omega");
	g_assert_true(audio_tags_read_local(dup_wma, &tags));
	g_assert_cmpstr(tags.title, ==, "Omega");
	g_assert_cmpstr(tags.album_artist, ==, "First");
	audio_tags_clear(&tags);

	g_autofree gchar *malformed = g_build_filename(
		dir, "malformed-utf8.flac", NULL);
	const gchar *bad[] = {
		"ALBUMARTIST=Bad\xffName", "COMPOSER=Comp\xc3\xa9",
		"DISCNUMBER=", "TITLE=Bad\xffTitle", "ARTIST="
	};
	g_assert_true(tag_fixture_add_flac_comments(base, malformed, bad,
		G_N_ELEMENTS(bad)));
	g_assert_true(audio_tags_read_local(malformed, &tags));
	g_assert_true(g_utf8_validate(tags.album_artist, -1, NULL));
	g_assert_cmpstr(tags.album_artist, ==, "Bad\xef\xbf\xbdName");
	g_assert_cmpstr(tags.composer, ==, "Compé");
	g_assert_cmpstr(tags.title, ==, "Bad\xef\xbf\xbdTitle");
	g_assert_cmpstr(tags.artist, ==, tags.album_artist);
	g_assert_cmpint(tags.disc, ==, 0);
	audio_tags_clear(&tags);
	remove_tree(dir);
	g_free(dir);
}

void audio_tags_register_asf_tests(void);

int main(int argc, char **argv)
{
	setlocale(LC_ALL, "C");
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/audio-tags/fixture-formats", test_fixture_formats);
	g_test_add_func("/audio-tags/mov-log-routing", test_mov_log_routing);
	g_test_add_func("/audio-tags/missing-tags", test_missing_tags);
	g_test_add_func("/audio-tags/malformed",
			test_malformed_and_unsupported);
	g_test_add_func("/audio-tags/unavailable-coverviewerxp",
			test_unavailable_and_coverviewerxp);
	g_test_add_func("/audio-tags/metadata-fields-edges",
			test_metadata_fields_edges);
	audio_tags_register_asf_tests();
	return g_test_run();
}
