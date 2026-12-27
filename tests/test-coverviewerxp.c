#include <glib.h>
#include <glib/gstdio.h>
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <string.h>

#include "General/coverviewerxp/cvr_config.h"
#include "libxmms/xmms_paths.h"
#include "General/coverviewerxp/cvr_covers.h"
#include "General/coverviewerxp/cvr_lrc.h"
#include "General/coverviewerxp/cvr_metadata.h"
#include "General/coverviewerxp/cvr_paths.h"
#include "Input/audio-tags.h"
#include "cvr_draw_tests.h"
#include "cvr_extra_tests.h"
#include "cvr_menu_tests.h"
#include "cvr_notify_tests.h"
#include "cvr_test_util.h"

static void test_lrc_parse_and_hybrid(void)
{
	const gchar *text =
		"[ti:Song]\n"
		"[ar:Artist]\n"
		"[offset:+500]\n"
		"[Verse]\n"
		"[00:01.00][00:03.50]Hello\n"
		"[00:02.25]World\n";
	CvrLrc *lrc = cvr_lrc_parse(text);

	g_assert_true(lrc->timed);
	g_assert_cmpint(lrc->offset_ms, ==, 500);
	g_assert_cmpint(lrc->lines->len, ==, 3);
	{
		const gchar *ti = g_hash_table_lookup(lrc->tags, "ti");
		const gchar *ar = g_hash_table_lookup(lrc->tags, "ar");
		g_assert_cmpstr(ti, ==, "Song");
		g_assert_cmpstr(ar, ==, "Artist");
	}
	g_assert_cmpint(cvr_lrc_active_line(lrc, -500), ==, -1);
	g_assert_cmpint(cvr_lrc_active_line(lrc, 500), ==, 0);
	g_assert_cmpint(cvr_lrc_active_line(lrc, 1750), ==, 1);
	g_assert_cmpint(cvr_lrc_active_line(lrc, 3000), ==, 2);
	g_assert_cmpstr(((CvrLrcLine *) g_ptr_array_index(lrc->lines, 2))->text,
			==, "Hello");
	cvr_lrc_free(lrc);

	lrc = cvr_lrc_parse("First line\nSecond line\n");
	g_assert_false(lrc->timed);
	g_assert_cmpint(lrc->lines->len, ==, 2);
	g_assert_cmpint(cvr_lrc_active_line(lrc, 1000), ==, -1);
	g_assert_cmpstr(((CvrLrcLine *) g_ptr_array_index(lrc->lines, 1))->text,
			==, "Second line");
	cvr_lrc_free(lrc);
}

static void test_paths_and_packaging_overrides(void)
{
	gchar *expected;

	g_setenv("XMMS_USER_DIR", "/snap/home/common/.xmms", TRUE);
	expected = g_build_filename("/snap/home/common/.xmms", "Covers", NULL);
	g_assert_cmpstr(cvr_cover_directory_default(), ==, expected);
	g_free(expected);
	expected = g_build_filename("/snap/home/common/.xmms", "Lyrics",
				    "A_B - C_D.lrc", NULL);
	g_assert_cmpstr(cvr_lyrics_file_path("A/B", "C\\D"), ==, expected);
	g_free(expected);
	g_unsetenv("XMMS_USER_DIR");

	g_setenv("XMMS_DATA_DIR", "/appdir/usr/share/xmms", TRUE);
	expected = g_build_filename("/appdir/usr/share/xmms", "coverviewerxp",
				    "empty_cover.jpg", NULL);
	g_assert_cmpstr(cvr_asset_path("empty_cover.jpg"), ==, expected);
	g_free(expected);
	g_unsetenv("XMMS_DATA_DIR");
	g_assert_cmpstr(cvr_sanitize_component("  a/b\tc  "), ==, "a_b_c");
	g_assert_cmpstr(cvr_sanitize_component(""), ==, "unknown");
}

static void append_frame(GByteArray *frames, const gchar *id,
			 const guint8 *payload, gsize len)
{
	guint32 size = (guint32) len;

	g_byte_array_append(frames, (const guint8 *) id, 4);
	g_byte_array_append(frames, (const guint8[]){ size >> 24, size >> 16,
			 size >> 8, size }, 4);
	g_byte_array_append(frames, (const guint8[]){ 0, 0 }, 2);
	g_byte_array_append(frames, payload, len);
}

static void append_text_frame(GByteArray *frames, const gchar *id,
			      const gchar *text)
{
	GByteArray *payload = g_byte_array_new();

	g_byte_array_append(payload, (const guint8[]){ 3 }, 1);
	g_byte_array_append(payload, (const guint8 *) text, strlen(text));
	append_frame(frames, id, payload->data, payload->len);
	g_byte_array_free(payload, TRUE);
}

static void append_ogg_page(GByteArray *out, const guint8 *payload,
			    gsize len)
{
	guint8 header[27] = { 'O', 'g', 'g', 'S', 0, 0, 0, 0, 0, 0, 0, 0,
		0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };

	header[27 - 1] = 1;
	g_byte_array_append(out, header, 27);
	g_byte_array_append(out, (const guint8[]){ (guint8) len }, 1);
	g_byte_array_append(out, payload, len);
}

static void append_raw_frame(GByteArray *frames, const gchar *id,
			     const guint8 *payload, gsize len)
{
	append_frame(frames, id, payload, len);
}

static void append_utf16_frame(GByteArray *frames, const gchar *id,
			       const gchar *text, gboolean little_endian)
{
	GByteArray *payload = g_byte_array_new();
	gsize i;
	guint8 bom[2] = { little_endian ? 0xff : 0xfe,
			  little_endian ? 0xfe : 0xff };

	g_byte_array_append(payload, (const guint8[]){ 1 }, 1);
	g_byte_array_append(payload, bom, 2);
	for (i = 0; text[i]; i++)
	{
		guint8 bytes[2];

		bytes[0] = little_endian ? (guint8) text[i] : 0;
		bytes[1] = little_endian ? 0 : (guint8) text[i];
		g_byte_array_append(payload, bytes, 2);
	}
	g_byte_array_append(payload, (const guint8[]){ 0, 0 }, 2);
	append_raw_frame(frames, id, payload->data, payload->len);
	g_byte_array_free(payload, TRUE);
}

static void test_utf16_tags(void)
{
	gchar *dir = g_dir_make_tmp("cvr-utf16-XXXXXX", NULL);
	gchar *path = g_build_filename(dir, "utf16.mp3", NULL);
	GByteArray *frames = g_byte_array_new();
	GByteArray *file = g_byte_array_new();
	guint32 tagsize;
	CvrTrackInfo *info;

	append_utf16_frame(frames, "TIT2", "Central Park Main Theme", TRUE);
	append_utf16_frame(frames, "TPE1", "Matt Gray", FALSE);
	append_utf16_frame(frames, "TALB", "Reformation", TRUE);
	tagsize = frames->len;
	g_byte_array_append(file, (const guint8 *) "ID3", 3);
	g_byte_array_append(file, (const guint8[]){ 3, 0, 0,
		(tagsize >> 21) & 0x7f, (tagsize >> 14) & 0x7f,
		(tagsize >> 7) & 0x7f, tagsize & 0x7f }, 7);
	g_byte_array_append(file, frames->data, frames->len);
	{
		gboolean written = g_file_set_contents(
			path, (const gchar *) file->data, file->len, NULL);
		g_assert_true(written);
	}
	info = cvr_track_info_from_file(path);
	g_assert_cmpstr(info->title, ==, "Central Park Main Theme");
	g_assert_cmpstr(info->artist, ==, "Matt Gray");
	g_assert_cmpstr(info->album, ==, "Reformation");
	cvr_track_info_free(info);
	g_byte_array_free(frames, TRUE);
	g_byte_array_free(file, TRUE);
	remove_tree(dir);
	g_free(path);
	g_free(dir);
}
static void test_metadata_id3_and_flac(void)
{
	gchar *dir = g_dir_make_tmp("cvr-meta-XXXXXX", NULL);
	gchar *mp3 = g_build_filename(dir, "01 - Artist - Title.mp3", NULL);
	gchar *flac = g_build_filename(dir, "empty.flac", NULL);
	gchar *ogg = g_build_filename(dir, "empty.ogg", NULL);
	GByteArray *ogg_data = g_byte_array_new();
	GByteArray *ogg_packet = g_byte_array_new();
	GByteArray *frames = g_byte_array_new();
	GByteArray *file = g_byte_array_new();
	GByteArray *comment = g_byte_array_new();
	GByteArray *flac_data = g_byte_array_new();
	guint32 tagsize, blen, pic_len;
	const guint8 picture[] = { 0x89, 'P', 'N', 'G', 1, 2, 3, 4 };
	CvrTrackInfo *info;
	const gchar *entries[] = { "TITLE=Flac Title", "ARTIST=Flac Artist",
				  "ALBUM=Flac Album" };
	const guint8 block_comment[] = { 0x84 };

	append_text_frame(frames, "TIT2", "ID3 Title");
	append_text_frame(frames, "TPE1", "ID3 Artist");
	append_text_frame(frames, "TALB", "ID3 Album");
	append_text_frame(frames, "TRCK", "7");
	append_text_frame(frames, "TYER", "2004");
	{
		GByteArray *apic = g_byte_array_new();
		g_byte_array_append(apic, (const guint8[]){ 3 }, 1);
		g_byte_array_append(apic, (const guint8 *) "image/png", 10);
		g_byte_array_append(apic, (const guint8[]){ 3, 0 }, 2);
		g_byte_array_append(apic, picture, sizeof(picture));
		append_frame(frames, "APIC", apic->data, apic->len);
		g_byte_array_free(apic, TRUE);
	}
	tagsize = frames->len;
	g_byte_array_append(file, (const guint8 *) "ID3", 3);
	g_byte_array_append(file, (const guint8[]){ 3, 0, 0,
		(tagsize >> 21) & 0x7f, (tagsize >> 14) & 0x7f,
		(tagsize >> 7) & 0x7f, tagsize & 0x7f }, 7);
	g_byte_array_append(file, frames->data, frames->len);
	{
		gboolean written = g_file_set_contents(
			mp3, (const gchar *) file->data, file->len, NULL);
		g_assert_true(written);
	}
	info = cvr_track_info_from_file(mp3);
	g_assert_cmpstr(info->title, ==, "ID3 Title");
	g_assert_cmpstr(info->artist, ==, "ID3 Artist");
	g_assert_cmpstr(info->album, ==, "ID3 Album");
	g_assert_cmpstr(info->track, ==, "7");
	g_assert_cmpstr(info->year, ==, "2004");
	g_assert_nonnull(info->cover);
	{
		gsize cover_size = g_bytes_get_size(info->cover);
		g_assert_cmpuint(cover_size, ==, sizeof(picture));
	}
	cvr_track_info_free(info);

	g_byte_array_append(comment, (const guint8[]){ 0x04, 0, 0, 0 }, 4);
	g_byte_array_append(comment, (const guint8 *) "test", 4);
	g_byte_array_append(comment, (const guint8[]){ 3, 0, 0, 0 }, 4);
	for (guint i = 0; i < G_N_ELEMENTS(entries); i++)
	{
		guint32 len = (guint32) strlen(entries[i]);
		g_byte_array_append(comment, (const guint8[]){ len, 0, 0, 0 }, 4);
		g_byte_array_append(comment, (const guint8 *) entries[i], len);
	}
	blen = comment->len;
	g_byte_array_append(flac_data, (const guint8 *) "fLaC", 4);
	g_byte_array_append(flac_data, (const guint8[]){ 4,
		(blen >> 16) & 0xff, (blen >> 8) & 0xff, blen & 0xff }, 4);
	g_byte_array_append(flac_data, comment->data, comment->len);
	pic_len = 4 + 4 + 10 + 4 + 16 + 4 + sizeof(picture);
	g_byte_array_append(flac_data, (const guint8[]){ 0x86,
		(pic_len >> 16) & 0xff, (pic_len >> 8) & 0xff, pic_len & 0xff }, 4);
	g_byte_array_append(flac_data, (const guint8[]){ 0, 0, 0, 3 }, 4);
	g_byte_array_append(flac_data, (const guint8[]){ 0, 0, 0, 10 }, 4);
	g_byte_array_append(flac_data, (const guint8 *) "image/png", 10);
	g_byte_array_append(flac_data, (const guint8[]){ 0, 0, 0, 0 }, 4);
	g_byte_array_append(flac_data, (const guint8[16]){ 0 }, 16);
	g_byte_array_append(flac_data, (const guint8[]){ 0, 0, 0,
		sizeof(picture) }, 4);
	g_byte_array_append(flac_data, picture, sizeof(picture));
	{
		gboolean written = g_file_set_contents(
			flac, (const gchar *) flac_data->data,
			flac_data->len, NULL);
		g_assert_true(written);
	}
	info = cvr_track_info_from_file(flac);
	g_assert_cmpstr(info->title, ==, "Flac Title");
	g_assert_cmpstr(info->artist, ==, "Flac Artist");
	g_assert_cmpstr(info->album, ==, "Flac Album");
	g_assert_nonnull(info->cover);
	{
		gsize cover_size = g_bytes_get_size(info->cover);
		g_assert_cmpuint(cover_size, ==, sizeof(picture));
	}
	cvr_track_info_free(info);

	g_byte_array_append(ogg_packet, (const guint8[]){ 1 }, 1);
	g_byte_array_append(ogg_packet, (const guint8 *) "vorbis", 6);
	g_byte_array_append(ogg_packet, (const guint8[]){ 0, 0 }, 2);
	append_ogg_page(ogg_data, ogg_packet->data, ogg_packet->len);
	g_byte_array_set_size(ogg_packet, 0);
	g_byte_array_append(ogg_packet, (const guint8[]){ 3 }, 1);
	g_byte_array_append(ogg_packet, (const guint8 *) "vorbis", 6);
	g_byte_array_append(ogg_packet, (const guint8[]){ 4, 0, 0, 0 }, 4);
	g_byte_array_append(ogg_packet, (const guint8 *) "test", 4);
	g_byte_array_append(ogg_packet, (const guint8[]){ 2, 0, 0, 0 }, 4);
	g_byte_array_append(ogg_packet, (const guint8[]){ 16, 0, 0, 0 }, 4);
	g_byte_array_append(ogg_packet, (const guint8 *) "TITLE=Ogg Title!", 16);
	{
		gchar *encoded = g_base64_encode(flac_data->data + blen + 12,
						 pic_len);
		gchar *entry = g_strdup_printf("METADATA_BLOCK_PICTURE=%s",
					       encoded);
		guint32 entry_len = (guint32) strlen(entry);

		g_byte_array_append(ogg_packet,
				    (const guint8[]){ entry_len & 0xff,
				    (entry_len >> 8) & 0xff,
				    (entry_len >> 16) & 0xff,
				    entry_len >> 24 }, 4);
		g_byte_array_append(ogg_packet,
				    (const guint8 *) entry, entry_len);
		g_free(entry);
		g_free(encoded);
	}
	append_ogg_page(ogg_data, ogg_packet->data, ogg_packet->len);
	{
		gboolean written = g_file_set_contents(
			ogg, (const gchar *) ogg_data->data,
			ogg_data->len, NULL);
		g_assert_true(written);
	}
	info = cvr_track_info_from_file(ogg);
	g_assert_cmpstr(info->title, ==, "Ogg Title!");
	g_assert_nonnull(info->cover);
	{
		gsize cover_size = g_bytes_get_size(info->cover);
		g_assert_cmpuint(cover_size, ==, sizeof(picture));
	}
	cvr_track_info_free(info);
	g_byte_array_free(ogg_packet, TRUE);
	g_byte_array_free(ogg_data, TRUE);

	g_byte_array_free(comment, TRUE);
	g_byte_array_free(flac_data, TRUE);
	g_byte_array_free(frames, TRUE);
	g_byte_array_free(file, TRUE);
	remove_tree(dir);
	g_free(mp3);
	g_free(flac);
	g_free(ogg);
	g_free(dir);
}

static void test_config_and_covers(void)
{
	gchar *dir = g_dir_make_tmp("cvr-cfg-XXXXXX", NULL);
	gchar *user = g_build_filename(dir, "user", NULL);
	gchar *track_dir = g_build_filename(dir, "album", NULL);
	gchar *covers_dir = g_build_filename(dir, "covers", NULL);
	gchar *track = g_build_filename(track_dir, "song.mp3", NULL);
	gchar *a = g_build_filename(track_dir, "back.jpg", NULL);
	gchar *b = g_build_filename(track_dir, "front.png", NULL);
	gchar *cover_copy = g_build_filename(covers_dir,
					     "Artist - Album.png", NULL);
	GdkPixbuf *pixbuf = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, 4, 4);
	CvrConfig cfg = { 0 };
	CvrTrackInfo info = { 0 };
	CvrCoverList *list;
	GError *error = NULL;
	gchar *dest;
	gchar *contents = NULL;

	g_mkdir_with_parents(track_dir, 0700);
	g_mkdir_with_parents(covers_dir, 0700);
	g_mkdir_with_parents(user, 0700);
	g_setenv("XMMS_USER_DIR", user, TRUE);
	gdk_pixbuf_fill(pixbuf, 0xff0000ff);
	gdk_pixbuf_save(pixbuf, a, "jpeg", NULL, NULL);
	gdk_pixbuf_save(pixbuf, b, "png", NULL, NULL);
	gdk_pixbuf_save(pixbuf, cover_copy, "png", NULL, NULL);
	g_object_unref(pixbuf);
	{
		gboolean written = g_file_set_contents(track, "audio", 5, NULL);
		g_assert_true(written);
	}

	cvr_config_init_defaults(&cfg);
	g_assert_false(cfg.slideshow); /* slideshow is opt-in */
	cfg.slideshow = TRUE;
	cfg.slideshow_interval_ms = 4000;
	g_free(cfg.cover_keywords);
	cfg.cover_keywords = g_strdup("front");
	cvr_config_save(&cfg);
	{
		gchar *cfg_file = xmms_user_path("config");
		gchar *legacy, *content;
		gboolean read_ok, wrote;

		/* Old configs carry a skinned= line; it must be ignored
		 * without errors and without migration. */
		g_assert_nonnull(cfg_file);
		read_ok = g_file_get_contents(cfg_file, &content, NULL, NULL);
		g_assert_true(read_ok);
		legacy = g_strdup_printf("%sskinned=FALSE\n", content);
		wrote = g_file_set_contents(cfg_file, legacy, -1, NULL);
		g_assert_true(wrote);
		g_free(legacy);
		g_free(content);
		g_free(cfg_file);
	}
	cvr_config_clear(&cfg);
	cvr_config_load(&cfg);
	g_assert_cmpint(cfg.slideshow_interval_ms, ==, 4000);
	g_assert_true(cfg.slideshow);	g_assert_cmpstr(cfg.cover_keywords, ==, "front");
	{
		gboolean prefix = g_str_has_prefix(cfg.cover_directory, user);
		gboolean suffix = g_str_has_suffix(cfg.cover_directory, "Covers");
		g_assert_true(prefix);
		g_assert_true(suffix);
	}

	info.title = "Song";
	info.artist = "Artist";
	info.album = "Album";
	list = cvr_covers_find(&info, track, covers_dir, "front back");
	g_assert_cmpuint(list->paths->len, ==, 3);
	{
		const gchar *first = g_ptr_array_index(list->paths, 0);
		const gchar *found = g_strrstr(first, "front");
		g_assert_nonnull(found);
	}
	dest = cvr_cover_add_from_file(&cfg, &info, cover_copy, &error);
	g_assert_nonnull(dest);
	g_assert_null(error);
	{
		gboolean dest_exists = g_file_test(dest, G_FILE_TEST_IS_REGULAR);
		g_assert_true(dest_exists);
	}
	g_assert_true(cvr_save_folder_icon(b, track_dir, &error));
	gchar *icon = g_build_filename(track_dir, "cover.png", NULL);
	gchar *desktop = g_build_filename(track_dir, ".directory", NULL);
	{
		gboolean icon_exists = g_file_test(icon, G_FILE_TEST_IS_REGULAR);
		gboolean read_ok = g_file_get_contents(desktop, &contents, NULL,
						       NULL);
		g_assert_true(icon_exists);
		g_assert_true(read_ok);
	}
	g_assert_nonnull(strstr(contents, "Icon=./cover.png"));
	g_free(contents);
	contents = NULL;
	g_free(icon);
	g_free(desktop);
	g_assert_true(cvr_cover_remove(dest, &error));
	g_assert_null(error);
	g_free(dest);
	cvr_cover_list_free(list);
	cvr_config_clear(&cfg);
	g_free(cover_copy);
	g_free(b);
	g_free(a);
	g_free(track);
	remove_tree(covers_dir);
	remove_tree(track_dir);
	remove_tree(user);
	remove_tree(dir);
	g_free(covers_dir);
	g_free(track_dir);
	g_free(user);
	g_free(dir);
}

static void test_provider_unavailable_fallback(void)
{
	gchar *dir = g_dir_make_tmp("cvr-no-provider-XXXXXX", NULL);
	gchar *path = g_build_filename(dir, "fallback.m4a", NULL);
	const guint8 fake_m4a[] = { 0, 0, 0, 24, 'f', 't', 'y', 'p',
		'M', '4', 'A', ' ' };
	AudioTags tags = { .artist = "stale", .track = 9 };
	CvrTrackInfo *info;
	gboolean written;

	written = g_file_set_contents(path, (const gchar *)fake_m4a,
				      sizeof fake_m4a, NULL);
	g_assert_true(written);
	g_setenv("XMMS_AUDIO_TAGS_MODULE", "/nonexistent/libxmms-audio-tags.so",
		 TRUE);
	g_assert_false(audio_tags_provider_available());
	g_assert_false(audio_tags_read_local(path, &tags));
	g_assert_null(tags.artist);
	g_assert_cmpint(tags.track, ==, 0);
	info = cvr_track_info_from_file(path);
	g_assert_cmpstr(info->title, ==, "fallback");
	g_assert_null(info->artist);
	cvr_track_info_free(info);
	g_unsetenv("XMMS_AUDIO_TAGS_MODULE");
	remove_tree(dir);
	g_free(path);
	g_free(dir);
}
int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/coverviewerxp/provider-unavailable",
			test_provider_unavailable_fallback);
	g_test_add_func("/coverviewerxp/lrc-hybrid", test_lrc_parse_and_hybrid);
	g_test_add_func("/coverviewerxp/paths",
			test_paths_and_packaging_overrides);
	g_test_add_func("/coverviewerxp/metadata",
			test_metadata_id3_and_flac);
	g_test_add_func("/coverviewerxp/utf16-tags", test_utf16_tags);
	g_test_add_func("/coverviewerxp/config-covers",
			test_config_and_covers);
	cvr_add_draw_tests();
	cvr_add_extra_tests();
	cvr_add_menu_tests();
	cvr_add_notify_tests();
	return g_test_run();
}
