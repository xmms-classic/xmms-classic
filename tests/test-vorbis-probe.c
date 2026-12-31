#include <fcntl.h>
#include <glib/gstdio.h>
#include <string.h>
#include <unistd.h>
#include "audio-fixture.h"
#include "Input/vorbis/editor.h"
#include "Input/vorbis/fileinfo_probe.h"
#include "Input/vorbis/vcedit.h"

static gchar *encode_vorbis(AudioFixtureContext *ctx, const char *name,
			    const char *tags, GError **error)
{
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 12000, 1, 440.0);

	return audio_fixture_encode_custom(ctx, &spec, name, "libvorbis",
					   "-c:a libvorbis -f ogg", tags,
					   error);
}

static guint32 ogg_crc(const guint8 *data, gsize length)
{
	guint32 crc = 0;

	for (gsize i = 0; i < length; i++)
	{
		crc ^= (guint32) data[i] << 24;
		for (guint bit = 0; bit < 8; bit++)
			crc = (crc & 0x80000000u) ?
				(crc << 1) ^ 0x04c11db7u : crc << 1;
	}
	return crc;
}

static gboolean ogg_page_span(const guint8 *data, gsize length, gsize *start,
			      gsize *end)
{
	gsize pos = 0, last = 0, last_end = 0;

	while (pos + 27 <= length)
	{
		if (memcmp(data + pos, "OggS", 4) != 0)
			return FALSE;
		guint segments = data[pos + 26];

		if (pos + 27 + segments > length)
			return FALSE;
		gsize payload = 0;

		for (guint i = 0; i < segments; i++)
			payload += data[pos + 27 + i];
		last = pos;
		last_end = pos + 27 + segments + payload;
		if (last_end > length)
			return FALSE;
		pos = last_end;
	}
	if (pos != length || last_end == 0)
		return FALSE;
	*start = last;
	*end = last_end;
	return TRUE;
}

static void ogg_fix_crc(GByteArray *bytes, gsize start, gsize end)
{
	memset(bytes->data + start + 22, 0, 4);
	guint32 crc = ogg_crc(bytes->data + start, end - start);

	bytes->data[start + 22] = crc & 0xff;
	bytes->data[start + 23] = (crc >> 8) & 0xff;
	bytes->data[start + 24] = (crc >> 16) & 0xff;
	bytes->data[start + 25] = (crc >> 24) & 0xff;
}

static gboolean ogg_set_last_granule(GByteArray *bytes, gint64 granule)
{
	gsize start = 0, end = 0;

	if (!ogg_page_span(bytes->data, bytes->len, &start, &end))
		return FALSE;
	guint64 raw = (guint64) granule;

	for (guint i = 0; i < 8; i++)
		bytes->data[start + 6 + i] = (raw >> (i * 8)) & 0xff;
	ogg_fix_crc(bytes, start, end);
	return TRUE;
}

static gboolean ogg_set_nominal_bitrate(GByteArray *bytes, gint value)
{
	for (gsize i = 0; i + 28 <= bytes->len; i++)
	{
		if (memcmp(bytes->data + i, "\x01vorbis", 7) != 0)
			continue;
		gsize target = i + 20;
		gsize pos = 0, start = 0, end = 0;
		gboolean found = FALSE;

		while (pos + 27 <= bytes->len)
		{
			if (memcmp(bytes->data + pos, "OggS", 4) != 0)
				return FALSE;
			guint segments = bytes->data[pos + 26];
			gsize payload = 0;

			for (guint j = 0; j < segments; j++)
				payload += bytes->data[pos + 27 + j];
			end = pos + 27 + segments + payload;
			if (end > bytes->len)
				return FALSE;
			if (target >= pos && target + 4 <= end)
			{
				start = pos;
				found = TRUE;
				break;
			}
			pos = end;
		}
		if (!found || end == 0)
			return FALSE;
		guint32 raw = (guint32) value;

		for (guint j = 0; j < 4; j++)
			bytes->data[target + j] = (raw >> (j * 8)) & 0xff;
		ogg_fix_crc(bytes, start, end);
		return TRUE;
	}
	return FALSE;
}

static gboolean write_large_sparse_ogg(const char *path, const guint8 *data,
				       gsize length, gint64 size)
{
	gsize start = 0, end = 0;

	if (!ogg_page_span(data, length, &start, &end) ||
	    start <= 0 || size < end || size <= start)
		return FALSE;
	gsize tail = end - start;
	int fd = g_open(path, O_CREAT | O_TRUNC | O_WRONLY, 0600);

	if (fd < 0)
		return FALSE;
	gboolean ok = write(fd, data, start) == (ssize_t) start &&
		lseek(fd, (off_t) (size - tail), SEEK_SET) >= 0 &&
		write(fd, data + start, tail) == (ssize_t) tail;
	if (close(fd) != 0)
		ok = FALSE;
	return ok;
}

static void test_editor_open_failure_cleanup(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("vorbis-editor-open-failure");
	GError *error = NULL;
	g_autofree gchar *data = NULL;
	gsize length = 0;

	audio_fixture_begin_case(ctx, "open-failure");
	g_autofree gchar *source = encode_vorbis(
		ctx, "source.ogg", "-metadata title=Rain", &error);
	g_assert_no_error(error);
	gboolean read = g_file_get_contents(source, &data, &length, &error);
	g_assert_true(read);
	g_assert_no_error(error);
	g_assert_cmpuint(length, >, 120);
	g_autofree gchar *truncated = g_build_filename(
		audio_fixture_case_dir(ctx), "truncated.ogg", NULL);
	gboolean written = g_file_set_contents(truncated, data, 120, &error);
	g_assert_true(written);
	g_assert_no_error(error);
	vcedit_state *state = vcedit_new_state();
	FILE *stream = fopen(truncated, "rb");

	g_assert_nonnull(stream);
	g_assert_cmpint(vcedit_open(state, stream), !=, 0);
	vcedit_clear(state);
	fclose(stream);
	g_assert_true(vorbis_editor_claim(source));
	g_assert_false(vorbis_editor_claim(truncated));
	g_assert_null(vorbis_file_info_probe(truncated, NULL));
}

static gboolean ogg_corrupt_comment_vendor(GByteArray *bytes)
{
	gsize pos = 0;

	while (pos + 27 <= bytes->len &&
	       memcmp(bytes->data + pos, "OggS", 4) == 0)
	{
		gsize segments = bytes->data[pos + 26];
		gsize header = 27 + segments;
		gsize payload = 0;

		if (pos + header > bytes->len)
			return FALSE;
		for (gsize i = 0; i < segments; i++)
			payload += bytes->data[pos + 27 + i];
		gsize end = pos + header + payload;

		if (end > bytes->len)
			return FALSE;
		for (gsize i = pos + header; i + 11 <= end; i++)
		{
			if (bytes->data[i] != 3 ||
			    memcmp(bytes->data + i + 1, "vorbis", 6) != 0)
				continue;
			bytes->data[i + 7] = 0xff;
			bytes->data[i + 8] = 0xff;
			bytes->data[i + 9] = 0xff;
			bytes->data[i + 10] = 0x7f;
			ogg_fix_crc(bytes, pos, end);
			return TRUE;
		}
		pos = end;
	}
	return FALSE;
}

static void test_comment_header_invalid_cleanup(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("vorbis-comment-invalid");
	GError *error = NULL;
	g_autofree gchar *data = NULL;
	gsize length = 0;

	audio_fixture_begin_case(ctx, "invalid-comment");
	g_autofree gchar *source = encode_vorbis(
		ctx, "source.ogg", "-metadata title=Rain", &error);
	g_assert_no_error(error);
	gboolean read = g_file_get_contents(source, &data, &length, &error);
	g_assert_true(read);
	g_assert_no_error(error);
	g_autoptr(GByteArray) bytes = g_byte_array_new();

	g_byte_array_append(bytes, (const guint8 *) data, length);
	g_assert_true(ogg_corrupt_comment_vendor(bytes));
	g_autofree gchar *malformed = g_build_filename(
		audio_fixture_case_dir(ctx), "malformed-comment.ogg", NULL);
	gboolean written = g_file_set_contents(
		malformed, (gchar *) bytes->data, bytes->len, &error);
	g_assert_true(written);
	g_assert_no_error(error);
	vcedit_state *state = vcedit_new_state();
	FILE *stream = fopen(malformed, "rb");

	g_assert_nonnull(stream);
	g_assert_cmpint(vcedit_open(state, stream), !=, 0);
	g_assert_nonnull(vcedit_error(state));
	vcedit_clear(state);
	fclose(stream);
	g_assert_false(vorbis_editor_claim(malformed));
	g_assert_null(vorbis_file_info_probe(malformed, NULL));
}

static void test_probe_malformed_metadata(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("vorbis-probe-malformed");
	GError *error = NULL;
	g_autofree gchar *data = NULL;
	gsize length = 0;

	audio_fixture_begin_case(ctx, "malformed");
	g_autofree gchar *source = encode_vorbis(ctx, "source.ogg", NULL,
						 &error);
	g_assert_no_error(error);
	gboolean read = g_file_get_contents(source, &data, &length, &error);
	g_assert_true(read);
	g_assert_no_error(error);
	GByteArray *bytes = g_byte_array_new();

	g_byte_array_append(bytes, (const guint8 *) data, length);
	g_assert_true(ogg_set_last_granule(bytes, G_MAXINT64));
	g_autofree gchar *huge = g_build_filename(
		audio_fixture_case_dir(ctx), "huge-granule.ogg", NULL);
	gboolean written = g_file_set_contents(huge, (gchar *) bytes->data,
					       bytes->len, &error);
	g_assert_true(written);
	g_assert_no_error(error);
	VorbisFileInfoResult *info = vorbis_file_info_probe(huge, NULL);

	g_assert_nonnull(info);
	g_assert_cmpint(info->rate, ==, 48000);
	g_assert_cmpint(info->minutes, ==, 0);
	g_assert_cmpint(info->seconds, ==, 0);
	g_assert_cmpint(info->avgbitrate, ==, 0);
	vorbis_file_info_result_free(info);

	g_byte_array_set_size(bytes, 0);
	g_byte_array_append(bytes, (const guint8 *) data, length);
	g_assert_true(ogg_set_nominal_bitrate(bytes, -1));
	g_autofree gchar *bad_nominal = g_build_filename(
		audio_fixture_case_dir(ctx), "bad-nominal.ogg", NULL);
	gboolean written_nominal = g_file_set_contents(
		bad_nominal, (gchar *) bytes->data, bytes->len, &error);
	g_assert_true(written_nominal);
	g_assert_no_error(error);
	info = vorbis_file_info_probe(bad_nominal, NULL);
	if (info)
	{
		g_assert_cmpint(info->bitrate, ==, 0);
		vorbis_file_info_result_free(info);
	}
	g_byte_array_unref(bytes);
}

static void test_probe_logical_stream_serial(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("vorbis-probe-serial");
	AudioFixturePcm one = audio_fixture_tone_clip(48000, 48000, 1, 440.0);
	AudioFixturePcm two = audio_fixture_tone_clip(48000, 96000, 1, 880.0);
	GError *error = NULL;
	g_autofree gchar *first = NULL;
	g_autofree gchar *second = NULL;

	audio_fixture_begin_case(ctx, "serial");
	first = audio_fixture_encode_custom(
		ctx, &one, "first.ogg", "libvorbis",
		"-c:a libvorbis -serial_offset 1 -f ogg", NULL, &error);
	g_assert_no_error(error);
	second = audio_fixture_encode_custom(
		ctx, &two, "second.ogg", "libvorbis",
		"-c:a libvorbis -serial_offset 2 -f ogg", NULL, &error);
	g_assert_no_error(error);
	g_autofree gchar *first_data = NULL, *second_data = NULL;
	gsize first_length = 0, second_length = 0;

	gboolean read = g_file_get_contents(first, &first_data, &first_length,
					    &error);
	g_assert_true(read);
	g_assert_no_error(error);
	read = g_file_get_contents(second, &second_data, &second_length,
				   &error);
	g_assert_true(read);
	g_assert_no_error(error);
	GByteArray *bytes = g_byte_array_new();

	g_byte_array_append(bytes, (const guint8 *) first_data, first_length);
	g_byte_array_append(bytes, (const guint8 *) second_data, second_length);
	g_autofree gchar *chained = g_build_filename(
		audio_fixture_case_dir(ctx), "chained.ogg", NULL);
	gboolean written = g_file_set_contents(chained, (gchar *) bytes->data,
					       bytes->len, &error);
	g_assert_true(written);
	g_assert_no_error(error);
	g_byte_array_unref(bytes);
	VorbisFileInfoResult *info = vorbis_file_info_probe(chained, NULL);

	g_assert_nonnull(info);
	g_assert_cmpint(info->minutes, ==, 0);
	g_assert_cmpint(info->seconds, ==, 1);
	vorbis_file_info_result_free(info);
}

static void test_probe_large_sparse_and_cancel(void)
{
	g_autoptr(AudioFixtureContext) ctx =
		audio_fixture_context_new("vorbis-probe-large");
	AudioFixturePcm spec = audio_fixture_tone_clip(48000, 48000, 1, 440.0);
	GError *error = NULL;
	g_autofree gchar *data = NULL;
	gsize length = 0;

	audio_fixture_begin_case(ctx, "large");
	g_autofree gchar *source = audio_fixture_encode_custom(
		ctx, &spec, "source.ogg", "libvorbis",
		"-c:a libvorbis -f ogg", NULL, &error);
	g_assert_no_error(error);
	gboolean read = g_file_get_contents(source, &data, &length, &error);
	g_assert_true(read);
	g_assert_no_error(error);
	g_autofree gchar *large = g_build_filename(
		audio_fixture_case_dir(ctx), "large.ogg", NULL);
	const gint64 size = 5LL * 1024 * 1024 * 1024;

	g_assert_true(write_large_sparse_ogg(large, (const guint8 *) data,
					     length, size));
	VorbisFileInfoResult *info = vorbis_file_info_probe(large, NULL);

	g_assert_nonnull(info);
	g_assert_cmpint(info->rate, ==, 48000);
	g_assert_cmpint(info->minutes, ==, 0);
	g_assert_cmpint(info->seconds, ==, 1);
	g_assert_cmpint(info->avgbitrate, ==, 0);
	g_assert_cmpint(info->filesize, ==, 0);
	vorbis_file_info_result_free(info);
	GCancellable *cancel = g_cancellable_new();

	g_cancellable_cancel(cancel);
	g_assert_null(vorbis_file_info_probe(source, cancel));
	g_object_unref(cancel);
}

void vorbis_register_probe_tests(void)
{
	g_test_add_func("/vorbis-comments/editor-open-failure-cleanup",
			test_editor_open_failure_cleanup);
	g_test_add_func("/vorbis-comments/comment-header-invalid-cleanup",
			test_comment_header_invalid_cleanup);
	g_test_add_func("/vorbis-comments/probe-malformed-metadata",
			test_probe_malformed_metadata);
	g_test_add_func("/vorbis-comments/probe-logical-stream-serial",
			test_probe_logical_stream_serial);
	g_test_add_func("/vorbis-comments/probe-large-sparse-and-cancel",
			test_probe_large_sparse_and_cancel);
}
