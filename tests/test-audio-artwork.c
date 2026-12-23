#include <glib/gstdio.h>
#include <locale.h>
#include <string.h>
#include <sys/stat.h>
#include "Input/audio-tags.h"
#include "General/coverviewerxp/cvr_covers.h"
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

static void run_ffmpeg(const gchar *command)
{
	int status = 0;
	GError *error = NULL;

	g_spawn_command_line_sync(command, NULL, NULL, &status, &error);
	g_assert_no_error(error);
	g_spawn_check_wait_status(status, &error);
	g_assert_no_error(error);
}

static gchar *make_fixture(const gchar *dir, const gchar *name,
			   const gchar *options, const gchar *tags)
{
	gchar *path = g_build_filename(dir, name, NULL);
	g_autofree gchar *quoted = g_shell_quote(path);
	g_autofree gchar *command = g_strdup_printf(
		"ffmpeg -nostdin -loglevel error -y -f lavfi -i sine=r=48000:d=0.5 "
		"%s %s %s", options, tags ? tags : "", quoted);

	run_ffmpeg(command);
	return path;
}

static gchar *make_cover(const gchar *dir, const gchar *name)
{
	gchar *path = g_build_filename(dir, name, NULL);
	g_autofree gchar *quoted = g_shell_quote(path);
	g_autofree gchar *command = g_strdup_printf(
		"ffmpeg -nostdin -loglevel error -y -f lavfi "
		"-i color=c=red:s=16x16:d=1 -frames:v 1 %s", quoted);

	run_ffmpeg(command);
	return path;
}

static gchar *make_attached_fixture(const gchar *dir, const gchar *name,
				    const gchar *cover, const gchar *options,
				    const gchar *tags)
{
	gchar *path = g_build_filename(dir, name, NULL);
	g_autofree gchar *quoted_cover = g_shell_quote(cover);
	g_autofree gchar *quoted_path = g_shell_quote(path);
	g_autofree gchar *command = g_strdup_printf(
		"ffmpeg -nostdin -loglevel error -y -f lavfi "
		"-i sine=r=48000:d=0.5 -i %s -map 0:a -map 1:v "
		"%s -c:v png -disposition:v attached_pic %s %s",
		quoted_cover, options, tags ? tags : "", quoted_path);

	run_ffmpeg(command);
	return path;
}

static void put_be32(GByteArray *out, guint32 value)
{
	g_byte_array_append(out, (const guint8[]){ value >> 24,
		(value >> 16) & 0xff, (value >> 8) & 0xff, value & 0xff }, 4);
}

static gchar *make_picture_metadata(const guint8 *image, gsize image_len,
				    const gchar *mime, guint width, guint height)
{
	GByteArray *picture = g_byte_array_new();
	gsize mime_len = strlen(mime);
	gchar *encoded;

	put_be32(picture, 3);
	put_be32(picture, (guint32) mime_len);
	g_byte_array_append(picture, (const guint8 *) mime, mime_len);
	put_be32(picture, 0);
	put_be32(picture, width);
	put_be32(picture, height);
	put_be32(picture, 24);
	put_be32(picture, 0);
	put_be32(picture, (guint32) image_len);
	g_byte_array_append(picture, image, image_len);
	encoded = g_base64_encode(picture->data, picture->len);
	g_byte_array_free(picture, TRUE);
	return encoded;
}

static void assert_artwork(const gchar *path, const guint8 *image,
			   gsize image_len)
{
	AudioArtwork artwork = { .width = 99, .height = 99 };
	const guint8 *data;
	gsize size;

	g_assert_true(audio_artwork_read_local(path, 0, 0, &artwork));
	g_assert_nonnull(artwork.bytes);
	g_assert_cmpuint(artwork.width, ==, 16);
	g_assert_cmpuint(artwork.height, ==, 16);
	data = g_bytes_get_data(artwork.bytes, &size);
	g_assert_cmpuint(size, ==, image_len);
	g_assert_cmpmem(data, size, image, image_len);
	audio_artwork_clear(&artwork);
	g_assert_null(artwork.bytes);
	g_assert_cmpuint(artwork.width, ==, 0);
	g_assert_cmpuint(artwork.height, ==, 0);
}

static void test_provider_artwork(void)
{
	gchar *dir = g_dir_make_tmp("xmms-artwork-XXXXXX", NULL);
	g_autofree gchar *cover = make_cover(dir, "cover.png");
	g_autofree gchar *cover_data = NULL;
	gsize cover_len = 0, length = 0;
	g_autofree gchar *picture = NULL;
	g_autofree gchar *opus_tags = NULL;
	g_autofree gchar *opus = NULL;
	g_autofree gchar *m4a = NULL;
	g_autofree gchar *plain_opus = NULL;
	g_autofree gchar *plain_m4a = NULL;
	static const gchar *tags =
		"-metadata artist=Trio -metadata title=Rain "
		"-metadata album=Weather -metadata track=3";
	AudioArtwork artwork = { .width = 99, .height = 99 };
	CvrTrackInfo *info;
	const guint8 *data;
	gsize size;
	gboolean ok;

	ok = g_file_get_contents(cover, &cover_data, &length, NULL);
	g_assert_true(ok);
	cover_len = length;
	g_assert_cmpuint(cover_len, >, 0);
	g_assert_true(audio_artwork_provider_available());
	picture = make_picture_metadata((const guint8 *) cover_data, cover_len,
					"image/png", 16, 16);
	opus_tags = g_strdup_printf("%s -metadata:s:a:0 "
				    "METADATA_BLOCK_PICTURE=%s",
				    tags, picture);
	opus = make_fixture(dir, "art.opus", "-c:a libopus -f ogg",
			    opus_tags);
	m4a = make_attached_fixture(dir, "art.m4a", cover,
				    "-c:a aac -f ipod", tags);
	plain_opus = make_fixture(dir, "plain.opus", "-c:a libopus -f ogg",
				  NULL);
	plain_m4a = make_fixture(dir, "plain.m4a", "-c:a aac -f ipod",
				 NULL);

	assert_artwork(opus, (const guint8 *) cover_data, cover_len);
	assert_artwork(m4a, (const guint8 *) cover_data, cover_len);

	info = cvr_track_info_from_file(opus);
	g_assert_cmpstr(info->title, ==, "Rain");
	g_assert_cmpstr(info->artist, ==, "Trio");
	g_assert_nonnull(info->cover);
	data = g_bytes_get_data(info->cover, &size);
	g_assert_cmpuint(size, ==, cover_len);
	g_assert_cmpmem(data, size, cover_data, cover_len);
	cvr_track_info_free(info);

	info = cvr_track_info_from_file(m4a);
	g_assert_cmpstr(info->title, ==, "Rain");
	g_assert_cmpstr(info->artist, ==, "Trio");
	g_assert_nonnull(info->cover);
	data = g_bytes_get_data(info->cover, &size);
	g_assert_cmpuint(size, ==, cover_len);
	g_assert_cmpmem(data, size, cover_data, cover_len);
	cvr_track_info_free(info);

	{
		AudioTags tags_value = { 0 };

		g_assert_true(audio_tags_read_local(plain_opus,
						    &tags_value));
		audio_tags_clear(&tags_value);
	}
	g_assert_false(audio_artwork_read_local(plain_opus, 0, 0,
						&artwork));
	g_assert_null(artwork.bytes);
	g_assert_cmpuint(artwork.width, ==, 0);
	g_assert_cmpuint(artwork.height, ==, 0);
	g_assert_false(audio_artwork_read_local(plain_m4a, 0, 0,
						&artwork));
	g_assert_null(artwork.bytes);
	info = cvr_track_info_from_file(plain_opus);
	g_assert_null(info->cover);
	g_assert_cmpstr(info->title, ==, "plain");
	cvr_track_info_free(info);

	{
		static const gchar *names[] = { "cover.jpg", "cover.gif",
						"cover.bmp" };
		static const gchar *mimes[] = { "image/jpeg", "image/gif",
						"image/bmp" };
		static const gchar *fixtures[] = { "art-jpeg.opus",
						   "art-gif.opus",
						   "art-bmp.opus" };

		for (guint i = 0; i < G_N_ELEMENTS(names); i++)
		{
			g_autofree gchar *image_path =
				make_cover(dir, names[i]);
			g_autofree gchar *image_data = NULL;
			g_autofree gchar *image_picture = NULL;
			g_autofree gchar *image_tags = NULL;
			g_autofree gchar *image_opus = NULL;
			gsize image_length = 0, len = 0;

			ok = g_file_get_contents(image_path, &image_data,
						 &len, NULL);
			g_assert_true(ok);
			image_length = len;
			image_picture = make_picture_metadata(
				(const guint8 *) image_data,
				image_length, mimes[i], 16, 16);
			image_tags = g_strdup_printf(
				"-metadata:s:a:0 "
				"METADATA_BLOCK_PICTURE=%s", image_picture);
			image_opus = make_fixture(dir, fixtures[i],
						  "-c:a libopus -f ogg",
						  image_tags);
			assert_artwork(image_opus,
				       (const guint8 *) image_data,
				       image_length);
		}
	}

	remove_tree(dir);
	g_free(dir);
}

static void test_artwork_limits(void)
{
	gchar *dir = g_dir_make_tmp("xmms-artwork-limits-XXXXXX", NULL);
	g_autofree gchar *cover = make_cover(dir, "cover.png");
	g_autofree gchar *cover_data = NULL;
	gsize cover_len = 0, length = 0;
	g_autofree gchar *picture = NULL;
	g_autofree gchar *opus_tags = NULL;
	g_autofree gchar *opus = NULL;
	g_autofree gchar *bad_picture = NULL;
	g_autofree gchar *bad_tags = NULL;
	g_autofree gchar *bad = NULL;
	g_autofree gchar *big_data = NULL;
	g_autofree gchar *big_picture = NULL;
	g_autofree gchar *big_tags = NULL;
	g_autofree gchar *big = NULL;
	g_autofree gchar *fifo = g_build_filename(dir, "pipe.opus", NULL);
	AudioArtwork artwork = { .width = 99, .height = 99 };
	gboolean ok;

	ok = g_file_get_contents(cover, &cover_data, &length, NULL);
	g_assert_true(ok);
	cover_len = length;
	picture = make_picture_metadata((const guint8 *) cover_data, cover_len,
					"image/png", 16, 16);
	opus_tags = g_strdup_printf("-metadata:s:a:0 "
				    "METADATA_BLOCK_PICTURE=%s", picture);
	opus = make_fixture(dir, "art.opus", "-c:a libopus -f ogg",
			    opus_tags);

	g_assert_false(audio_artwork_read_local(opus, cover_len - 1, 0,
						&artwork));
	g_assert_null(artwork.bytes);
	g_assert_false(audio_artwork_read_local(opus, 0, 255, &artwork));
	g_assert_null(artwork.bytes);
	g_assert_true(audio_artwork_read_local(opus, cover_len, 256,
					       &artwork));
	audio_artwork_clear(&artwork);

	bad_picture = make_picture_metadata((const guint8 *) "not an image", 12,
					    "image/png", 16, 16);
	bad_tags = g_strdup_printf("-metadata:s:a:0 "
				   "METADATA_BLOCK_PICTURE=%s", bad_picture);
	bad = make_fixture(dir, "bad.opus", "-c:a libopus -f ogg", bad_tags);
	g_assert_false(audio_artwork_read_local(bad, 0, 0, &artwork));
	g_assert_null(artwork.bytes);

	big_data = g_strndup(cover_data, cover_len);
	big_data[16] = 0;
	big_data[17] = 0;
	big_data[18] = 0x13;
	big_data[19] = 0x88;
	big_data[20] = 0;
	big_data[21] = 0;
	big_data[22] = 0x13;
	big_data[23] = 0x88;
	big_picture = make_picture_metadata((const guint8 *) big_data,
					    cover_len, "image/png", 5000,
					    5000);
	big_tags = g_strdup_printf("-metadata:s:a:0 "
				   "METADATA_BLOCK_PICTURE=%s", big_picture);
	big = make_fixture(dir, "big.opus", "-c:a libopus -f ogg", big_tags);
	g_assert_false(audio_artwork_read_local(big, 0, 0, &artwork));
	g_assert_null(artwork.bytes);

	g_assert_false(audio_artwork_read_local(NULL, 0, 0, &artwork));
	g_assert_false(audio_artwork_read_local("", 0, 0, &artwork));
	g_assert_false(audio_artwork_read_local("/no/such/track.opus", 0, 0,
						&artwork));
	g_assert_false(audio_artwork_read_local(
		"https://example.invalid/a.opus", 0, 0, &artwork));
	g_assert_false(audio_artwork_read_local(dir, 0, 0, &artwork));
	g_assert_cmpint(mkfifo(fifo, 0600), ==, 0);
	g_assert_false(audio_artwork_read_local(fifo, 0, 0, &artwork));
	g_assert_false(audio_artwork_read_local(NULL, 0, 0, NULL));
	g_assert_null(artwork.bytes);
	g_assert_cmpuint(artwork.width, ==, 0);
	audio_artwork_clear(&artwork);
	audio_artwork_clear(NULL);

	remove_tree(dir);
	g_free(dir);
}

static void test_unavailable_fallback(void)
{
	gchar *dir = g_dir_make_tmp("xmms-artwork-unavailable-XXXXXX", NULL);
	g_autofree gchar *path = g_build_filename(dir, "fallback.m4a", NULL);
	g_autofree gchar *cover = g_build_filename(dir, "front.jpg", NULL);
	const guint8 fake_m4a[] = { 0, 0, 0, 24, 'f', 't', 'y', 'p',
		'M', '4', 'A', ' ' };
	AudioTags tags = { .artist = "stale", .track = 9 };
	AudioArtwork artwork = { .width = 99, .height = 99 };
	CvrTrackInfo *info;
	CvrCoverList *covers;
	gboolean ok;

	ok = g_file_set_contents(path, (const gchar *) fake_m4a,
				 sizeof fake_m4a, NULL);
	g_assert_true(ok);
	ok = g_file_set_contents(cover, "image", 5, NULL);
	g_assert_true(ok);
	g_setenv("XMMS_AUDIO_TAGS_MODULE", "/nonexistent/libxmms-audio-tags.so",
		 TRUE);
	g_assert_false(audio_tags_provider_available());
	g_assert_false(audio_artwork_provider_available());
	g_assert_false(audio_tags_read_local(path, &tags));
	g_assert_null(tags.artist);
	g_assert_cmpint(tags.track, ==, 0);
	g_assert_false(audio_artwork_read_local(path, 0, 0, &artwork));
	g_assert_null(artwork.bytes);
	g_assert_cmpuint(artwork.width, ==, 0);
	info = cvr_track_info_from_file(path);
	g_assert_cmpstr(info->title, ==, "fallback");
	g_assert_null(info->artist);
	g_assert_null(info->cover);
	covers = cvr_covers_find(info, path, NULL, "front");
	g_assert_cmpuint(covers->paths->len, ==, 1);
	cvr_cover_list_free(covers);
	cvr_track_info_free(info);
	g_unsetenv("XMMS_AUDIO_TAGS_MODULE");
	remove_tree(dir);
	g_free(dir);
}

int main(int argc, char **argv)
{
	setlocale(LC_ALL, "C");
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/audio-artwork/provider", test_provider_artwork);
	g_test_add_func("/audio-artwork/limits", test_artwork_limits);
	g_test_add_func("/audio-artwork/unavailable",
			test_unavailable_fallback);
	return g_test_run();
}
