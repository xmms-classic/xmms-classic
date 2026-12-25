#include <glib/gstdio.h>
#include <locale.h>
#include <string.h>
#include <sys/stat.h>
#include "Input/audio-tags.h"
#include "General/coverviewerxp/cvr_metadata.h"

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

static void put_le16(GByteArray *out, guint16 value)
{
	g_byte_array_append(out, (const guint8[]){ value & 0xff, value >> 8 }, 2);
}

static void put_le32(GByteArray *out, guint32 value)
{
	g_byte_array_append(out, (const guint8[]){ value & 0xff,
		(value >> 8) & 0xff, (value >> 16) & 0xff, value >> 24 }, 4);
}

static gchar *write_ape(const gchar *dir, const gchar *name,
			gboolean tagged)
{
	static const guint8 zeros[16];
	gchar *path = g_build_filename(dir, name, NULL);
	GByteArray *out = g_byte_array_new();
	GByteArray *items = NULL;
	const gchar *keys[] = { "Title", "Artist", "Album", "Track", "Year" };
	const gchar *values[] = { "Rain", "Trio", "Weather", "3", "2025" };
	guint32 tag_size = 0;

	g_byte_array_append(out, (const guint8 *)"MAC ", 4);
	put_le16(out, 3990);
	put_le16(out, 0);
	put_le32(out, 52);
	put_le32(out, 24);
	put_le32(out, 4);
	put_le32(out, 0);
	put_le32(out, 16);
	put_le32(out, 0);
	put_le32(out, 0);
	g_byte_array_append(out, zeros, 16);
	put_le16(out, 2000);
	put_le16(out, 0);
	put_le32(out, 64);
	put_le32(out, 64);
	put_le32(out, 1);
	put_le16(out, 16);
	put_le16(out, 1);
	put_le32(out, 44100);
	put_le32(out, 80);
	g_byte_array_append(out, zeros, 16);
	if (tagged)
	{
		items = g_byte_array_new();
		for (guint i = 0; i < G_N_ELEMENTS(keys); i++)
		{
			gsize value_len = strlen(values[i]);
			put_le32(items, value_len);
			put_le32(items, 0);
			g_byte_array_append(items, (const guint8 *)keys[i],
					    strlen(keys[i]) + 1);
			g_byte_array_append(items, (const guint8 *)values[i],
					    value_len);
		}
		tag_size = items->len + 32;
		g_byte_array_append(out, (const guint8 *)"APETAGEX", 8);
		put_le32(out, 2000);
		put_le32(out, tag_size);
		put_le32(out, G_N_ELEMENTS(keys));
		put_le32(out, (1U << 31) | (1U << 29));
		g_byte_array_append(out, zeros, 8);
		g_byte_array_append(out, items->data, items->len);
		g_byte_array_append(out, (const guint8 *)"APETAGEX", 8);
		put_le32(out, 2000);
		put_le32(out, tag_size);
		put_le32(out, G_N_ELEMENTS(keys));
		put_le32(out, 0);
		g_byte_array_append(out, zeros, 8);
		g_byte_array_free(items, TRUE);
	}
	gboolean written = g_file_set_contents(path,
		(const gchar *)out->data, out->len, NULL);

	g_assert_true(written);
	g_byte_array_free(out, TRUE);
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
	audio_tags_clear(&tags);
	g_assert_null(tags.artist);
	g_assert_null(tags.title);
	g_assert_null(tags.album);
	g_assert_null(tags.date);
	g_assert_null(tags.genre);
	g_assert_null(tags.comment);
	g_assert_cmpint(tags.track, ==, 0);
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
	g_assert_cmpint(tags.track, ==, 0);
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
	static const gchar *tags =
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata album=Weather -metadata track=3 "
		"-metadata date=2025-04-12 -metadata genre=Jazz "
		"-metadata comment=Live";
	g_autofree gchar *m4a = make_fixture(dir, "tagged.m4a",
		"-c:a aac -f ipod", tags);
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
	static const gchar *tags =
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata album=Weather -metadata track=3 "
		"-metadata date=2025-04-12 -metadata genre=Jazz "
		"-metadata comment=Live";
	g_autofree gchar *opus = make_fixture(dir, "tagged.opus",
		"-c:a libopus -f ogg", tags);
	g_autofree gchar *m4a = make_fixture(dir, "tagged.m4a",
		"-c:a aac -f ipod", tags);
	g_autofree gchar *alac = make_fixture(dir, "tagged-alac.m4a",
		"-c:a alac -f mp4", tags);
	g_autofree gchar *adts = make_fixture(dir, "tagged.aac",
		"-c:a aac -write_id3v2 1 -f adts", tags);
	g_autofree gchar *wma = make_fixture(dir, "tagged.wma",
		"-c:a wmav2 -f asf", tags);
	g_autofree gchar *ape = write_ape(dir, "tagged.ape", TRUE);

	g_assert_true(audio_tags_provider_available());
	assert_tags(opus);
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
	g_autofree gchar *ape = write_ape(dir, "plain.ape", FALSE);
	AudioTags tags;

	assert_no_tags(opus);
	assert_no_tags(ape);
	g_assert_true(audio_tags_read_local(partial, &tags));
	g_assert_cmpstr(tags.title, ==, "Only");
	g_assert_null(tags.artist);
	g_assert_null(tags.album);
	g_assert_cmpint(tags.track, ==, 0);
	g_assert_cmpint(tags.year, ==, 0);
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
	gboolean ok;

	ok = g_file_set_contents(empty, "", 0, NULL);
	g_assert_true(ok);
	ok = g_file_set_contents(junk, "not audio at all", 16, NULL);
	g_assert_true(ok);
	ok = g_file_get_contents(m4a, &contents, &length, NULL);
	g_assert_true(ok);
	ok = g_file_set_contents(truncated, contents, MIN(length, 24), NULL);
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
	g_assert_false(audio_tags_read_local(wav, &tags));
	g_assert_false(audio_tags_read_local(fifo, &tags));
	g_assert_null(tags.artist);
	g_assert_cmpint(tags.track, ==, 0);
	remove_tree(dir);
	g_free(dir);
}

static void test_unavailable_and_coverviewerxp(void)
{
	gchar *dir = g_dir_make_tmp("xmms-tags-cvr-XXXXXX", NULL);
	static const gchar *tags =
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata album=Weather -metadata track=3 "
		"-metadata date=2025-04-12 -metadata genre=Jazz "
		"-metadata comment=Live";
	g_autofree gchar *opus = make_fixture(dir, "tagged.opus",
		"-c:a libopus -f ogg", tags);
	g_autofree gchar *m4a = make_fixture(dir, "tagged.m4a",
		"-c:a aac -f ipod", tags);
	g_autofree gchar *ape = write_ape(dir, "tagged.ape", TRUE);
	g_autofree gchar *id3 = g_build_filename(dir, "native.mp3", NULL);
	AudioTags audio;
	CvrTrackInfo *info;

	const guint8 native[] = {
		'I', 'D', '3', 3, 0, 0, 0, 0, 0, 31,
		'T', 'I', 'T', '2', 0, 0, 0, 7, 0, 0, 3,
		'N', 'a', 't', 'i', 'v', 'e',
		'T', 'P', 'E', '1', 0, 0, 0, 4, 0, 0, 3, 'A', 'r', 't'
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
	cvr_track_info_free(info);

	info = cvr_track_info_from_file(ape);
	g_assert_cmpstr(info->title, ==, "Rain");
	g_assert_cmpstr(info->artist, ==, "Trio");
	g_assert_cmpstr(info->album, ==, "Weather");
	g_assert_cmpstr(info->track, ==, "3");
	g_assert_cmpstr(info->year, ==, "2025");
	cvr_track_info_free(info);

	info = cvr_track_info_from_file(id3);
	g_assert_cmpstr(info->title, ==, "Native");
	g_assert_cmpstr(info->artist, ==, "Art");
	cvr_track_info_free(info);
	remove_tree(dir);
	g_free(dir);
}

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
	return g_test_run();
}
