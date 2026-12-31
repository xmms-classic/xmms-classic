#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <glib.h>
#include <glib/gstdio.h>

#include "../Input/id3-edit.h"

struct FrameView {
	const guint8 *payload;
	size_t size;
};

static void put_syncsafe(guint8 *out, guint32 value)
{
	out[0] = (value >> 21) & 0x7f;
	out[1] = (value >> 14) & 0x7f;
	out[2] = (value >> 7) & 0x7f;
	out[3] = value & 0x7f;
}

static guint32 get_syncsafe(const guint8 *in)
{
	return ((guint32)(in[0] & 0x7f) << 21) |
	       ((guint32)(in[1] & 0x7f) << 14) |
	       ((guint32)(in[2] & 0x7f) << 7) |
	       (in[3] & 0x7f);
}

static guint32 get_big_endian(const guint8 *in)
{
	return (guint32)in[0] << 24 | (guint32)in[1] << 16 |
	       (guint32)in[2] << 8 | in[3];
}

static void put_big_endian(guint8 *out, guint32 value)
{
	out[0] = (value >> 24) & 0xff;
	out[1] = (value >> 16) & 0xff;
	out[2] = (value >> 8) & 0xff;
	out[3] = value & 0xff;
}

static void append_frame(GByteArray *out, const char *id,
			 const guint8 *payload, size_t size, guint version)
{
	guint8 header[10] = { 0 };

	memcpy(header, id, 4);
	if (version == 4)
		put_syncsafe(header + 4, size);
	else
		put_big_endian(header + 4, size);
	g_byte_array_append(out, header, sizeof (header));
	g_byte_array_append(out, payload, size);
}

static GByteArray *build_file(guint version, const GByteArray *frames,
			      const guint8 *audio, size_t audio_size)
{
	GByteArray *file = g_byte_array_new();
	guint8 header[10] = { 'I', 'D', '3', 0, 0, 0, 0, 0, 0, 0 };

	header[3] = version;
	put_syncsafe(header + 6, frames->len);
	g_byte_array_append(file, header, sizeof (header));
	g_byte_array_append(file, frames->data, frames->len);
	g_byte_array_append(file, audio, audio_size);
	return file;
}

static GByteArray *read_bytes(const char *filename)
{
	gchar *contents = NULL;
	gsize length = 0;

	gboolean read = g_file_get_contents(filename, &contents, &length, NULL);
	g_assert_true(read);
	return g_byte_array_new_take((guint8 *)contents, length);
}

static void create_fixture(char *filename, const GByteArray *bytes)
{
	if (!g_file_test(filename, G_FILE_TEST_EXISTS))
	{
		int fd = g_mkstemp(filename);
		int closed;

		g_assert_cmpint(fd, !=, -1);
		closed = close(fd);
		g_assert_cmpint(closed, ==, 0);
	}
	gboolean written = g_file_set_contents(filename,
					       (const gchar *)bytes->data,
					       bytes->len, NULL);

	g_assert_true(written);
}

static gboolean find_frame(const GByteArray *file, const char *id,
			   guint version, struct FrameView *view)
{
	size_t pos = 10;
	size_t end = 10 + get_syncsafe(file->data + 6);

	g_assert_cmpuint(file->len, >=, end);
	while (pos + 10 <= end && file->data[pos])
	{
		guint32 size = version == 4 ?
			get_syncsafe(file->data + pos + 4) :
			get_big_endian(file->data + pos + 4);

		if (size > end - pos - 10)
			return FALSE;
		if (!memcmp(file->data + pos, id, 4))
		{
			view->payload = file->data + pos + 10;
			view->size = size;
			return TRUE;
		}
		pos += 10 + size;
	}
	return FALSE;
}

static gchar *decode_text_data(guint8 encoding, const guint8 *text,
			       size_t size)
{
	if (encoding == 0 || encoding == 3)
	{
		const char *bytes = (const char *)text;
		size_t length = strnlen(bytes, size);

		return g_strndup(bytes, length);
	}
	if (encoding == 1 || encoding == 2)
	{
		GError *error = NULL;
		gchar *result = g_convert((const char *)text, size, "UTF-8",
					  encoding == 1 ? "UTF-16" :
					  "UTF-16BE", NULL, NULL, &error);

		if (error)
			g_error_free(error);
		return result;
	}
	return NULL;
}

static gchar *decode_text(const guint8 *payload, size_t size)
{
	if (size < 1)
		return NULL;
	return decode_text_data(payload[0], payload + 1, size - 1);
}

static gchar *comment_text(const struct FrameView *frame)
{
	size_t offset = 4;

	if (frame->size < 5)
		return NULL;
	if (frame->payload[0] == 1 || frame->payload[0] == 2)
	{
		for (; offset + 1 < frame->size; offset += 2)
			if (!frame->payload[offset] &&
			    !frame->payload[offset + 1])
			{
				offset += 2;
				break;
			}
	}
	else
	{
		while (offset < frame->size && frame->payload[offset])
			offset++;
		offset++;
	}
	return decode_text_data(frame->payload[0],
				frame->payload + offset, frame->size - offset);
}

static void assert_frame_text(const GByteArray *file, guint version,
			      const char *id, const char *expected)
{
	struct FrameView frame;
	g_autofree gchar *text = NULL;

	gboolean found = find_frame(file, id, version, &frame);
	g_assert_true(found);
	text = decode_text(frame.payload, frame.size);
	g_assert_cmpstr(text, ==, expected);
}

static void assert_audio_suffix(const GByteArray *file,
				const guint8 *audio, size_t audio_size)
{
	g_assert_cmpuint(file->len, >=, audio_size);
	g_assert_cmpmem(file->data + file->len - audio_size, audio_size,
			audio, audio_size);
}

static void assert_unknown_preserved(const GByteArray *file, guint version,
				     const char *id,
				     const guint8 *payload, size_t size)
{
	struct FrameView frame;

	gboolean found = find_frame(file, id, version, &frame);

	g_assert_true(found);
	g_assert_cmpuint(frame.size, ==, size);
	g_assert_cmpmem(frame.payload, frame.size, payload, size);
}

static const guint8 sample_audio[] = {
	0xff, 0xfb, 0x90, 0x64, 0x10, 0x20, 0x30, 0x40,
	'p', 'a', 'y', 'l', 'o', 'a', 'd'
};

static void test_id3v23_round_trip(void)
{
	g_autofree char *filename = g_build_filename(g_get_tmp_dir(), "xmms-id3edit-v23-XXXXXX", NULL);
	const guint8 old_title[] = { 0, 'o', 'l', 'd' };
	const guint8 txxx[] = { 3, 'k', 'e', 'y', 0, 'v', 'a', 'l' };
	const guint8 priv[] = { 0x01, 0x02, 0x00, 0x03 };
	g_autoptr(GByteArray) frames = g_byte_array_new();
	Id3EditFields fields = {
		.title = "T\303\251l\303\251", .artist = "Artist",
		.album = "Album", .comment = "Comment",
		.year = "2023", .track = "12", .genre = 9,
	};
	gboolean found = FALSE;
	char *error = NULL;
	struct FrameView comment;

	append_frame(frames, "TXXX", txxx, sizeof (txxx), 3);
	append_frame(frames, "TIT2", old_title, sizeof (old_title), 3);
	append_frame(frames, "PRIV", priv, sizeof (priv), 3);
	g_autoptr(GByteArray) input =
		build_file(3, frames, sample_audio, sizeof (sample_audio));
	create_fixture(filename, input);
	int mode_result = chmod(filename, 0640);
	g_assert_cmpint(mode_result, ==, 0);

	g_assert_true(id3_edit_v2_write(filename, &fields, &found, &error));
	g_assert_true(found);
	g_assert_null(error);
	g_autoptr(GByteArray) output = read_bytes(filename);
	struct stat st;

	g_assert_cmpint(stat(filename, &st), ==, 0);
	g_assert_cmpint(st.st_mode & 0777, ==, 0640);
	g_assert_cmpint(output->data[3], ==, 3);
	assert_unknown_preserved(output, 3, "TXXX", txxx, sizeof (txxx));
	assert_unknown_preserved(output, 3, "PRIV", priv, sizeof (priv));
	assert_frame_text(output, 3, "TIT2", fields.title);
	assert_frame_text(output, 3, "TPE1", fields.artist);
	assert_frame_text(output, 3, "TALB", fields.album);
	assert_frame_text(output, 3, "TYER", fields.year);
	assert_frame_text(output, 3, "TRCK", fields.track);
	assert_frame_text(output, 3, "TCON", "(9)");
	gboolean has_comment = find_frame(output, "COMM", 3, &comment);
	g_assert_true(has_comment);
	g_autofree gchar *comment_value = comment_text(&comment);
	g_assert_cmpstr(comment_value, ==, fields.comment);
	assert_audio_suffix(output, sample_audio, sizeof (sample_audio));
	g_assert_cmpuint(output->len, ==,
			 10 + get_syncsafe(output->data + 6) +
			 sizeof (sample_audio));
	g_unlink(filename);
}

static void test_id3v24_round_trip(void)
{
	g_autofree char *filename = g_build_filename(g_get_tmp_dir(), "xmms-id3edit-v24-XXXXXX", NULL);
	const guint8 old_title[] = { 3, 'o', 'l', 'd' };
	const guint8 priv[] = { 0xaa, 0xbb, 0xcc };
	guint8 *txxx = g_malloc0(200);
	g_autoptr(GByteArray) frames = g_byte_array_new();
	Id3EditFields fields = {
		.title = "New title", .artist = "New artist",
		.album = "New album", .comment = "New comment",
		.year = "2024", .track = "7", .genre = 9,
	};
	gboolean found = FALSE;
	char *error = NULL;
	struct FrameView comment;

	txxx[0] = 3;
	memcpy(txxx + 1, "key", 3);
	memset(txxx + 5, 'Z', 195);
	append_frame(frames, "TXXX", txxx, 200, 4);
	append_frame(frames, "TIT2", old_title, sizeof (old_title), 4);
	append_frame(frames, "PRIV", priv, sizeof (priv), 4);
	g_autoptr(GByteArray) input =
		build_file(4, frames, sample_audio, sizeof (sample_audio));
	create_fixture(filename, input);
	int mode_result = chmod(filename, 0604);
	g_assert_cmpint(mode_result, ==, 0);

	g_assert_true(id3_edit_v2_write(filename, &fields, &found, &error));
	g_assert_true(found);
	g_assert_null(error);
	g_autoptr(GByteArray) output = read_bytes(filename);
	struct stat st;

	g_assert_cmpint(stat(filename, &st), ==, 0);
	g_assert_cmpint(st.st_mode & 0777, ==, 0604);
	g_assert_cmpint(output->data[3], ==, 4);
	assert_unknown_preserved(output, 4, "TXXX", txxx, 200);
	assert_unknown_preserved(output, 4, "PRIV", priv, sizeof (priv));
	assert_frame_text(output, 4, "TIT2", fields.title);
	assert_frame_text(output, 4, "TPE1", fields.artist);
	assert_frame_text(output, 4, "TALB", fields.album);
	assert_frame_text(output, 4, "TDRC", fields.year);
	assert_frame_text(output, 4, "TRCK", fields.track);
	assert_frame_text(output, 4, "TCON", "9");
	gboolean has_comment = find_frame(output, "COMM", 4, &comment);
	g_assert_true(has_comment);
	g_autofree gchar *comment_value = comment_text(&comment);
	g_assert_cmpstr(comment_value, ==, fields.comment);
	assert_audio_suffix(output, sample_audio, sizeof (sample_audio));
	g_assert_cmpuint(output->len, ==,
			 10 + get_syncsafe(output->data + 6) +
			 sizeof (sample_audio));
	g_free(txxx);
	g_unlink(filename);
}

static void assert_v1_field(const guint8 *tag, size_t offset,
			    size_t length, const char *expected)
{
	size_t actual_length = strnlen((const char *)tag + offset, length);

	g_assert_cmpuint(actual_length, ==, strlen(expected));
	g_assert_cmpmem(tag + offset, strlen(expected),
			expected, strlen(expected));
}

static void test_id3v1_fallback_update_remove(void)
{
	g_autofree char *filename = g_build_filename(g_get_tmp_dir(), "xmms-id3edit-v1-XXXXXX", NULL);
	g_autoptr(GByteArray) input = g_byte_array_new();
	Id3EditFields fields = {
		.title = "Title", .artist = "Artist", .album = "Album",
		.comment = "Comment", .year = "2025", .track = "7",
		.genre = 9,
	};

	g_byte_array_append(input, sample_audio, sizeof (sample_audio));
	create_fixture(filename, input);
	g_assert_null(id3_edit_save(filename, &fields, TRUE));
	g_autoptr(GByteArray) tagged = read_bytes(filename);
	const guint8 *tag = tagged->data + tagged->len - 128;

	g_assert_cmpuint(tagged->len, ==, sizeof (sample_audio) + 128);
	g_assert_cmpmem(tagged->data, sizeof (sample_audio),
			sample_audio, sizeof (sample_audio));
	g_assert_cmpmem(tag, 3, "TAG", 3);
	assert_v1_field(tag, 3, 30, fields.title);
	assert_v1_field(tag, 33, 30, fields.artist);
	assert_v1_field(tag, 63, 30, fields.album);
	assert_v1_field(tag, 93, 4, fields.year);
	assert_v1_field(tag, 97, 28, fields.comment);
	g_assert_cmpint(tag[125], ==, 0);
	g_assert_cmpint(tag[126], ==, 7);
	g_assert_cmpint(tag[127], ==, 9);

	fields.title = "Updated";
	fields.track = "";
	fields.genre = ID3_EDIT_GENRE_UNCHANGED;
	g_assert_null(id3_edit_save(filename, &fields, TRUE));
	g_autoptr(GByteArray) updated = read_bytes(filename);
	const guint8 *updated_tag = updated->data + updated->len - 128;

	g_assert_cmpuint(updated->len, ==, sizeof (sample_audio) + 128);
	g_assert_cmpmem(updated->data, sizeof (sample_audio),
			sample_audio, sizeof (sample_audio));
	assert_v1_field(updated_tag, 3, 30, "Updated");
	assert_v1_field(updated_tag, 97, 30, fields.comment);
	g_assert_cmpint(updated_tag[127], ==, 9);

	g_assert_null(id3_edit_v1_remove(filename));
	g_autoptr(GByteArray) removed = read_bytes(filename);
	g_assert_cmpmem(removed->data, removed->len,
			sample_audio, sizeof (sample_audio));
	g_autofree char *no_tag = id3_edit_v1_remove(filename);
	g_assert_nonnull(no_tag);
	g_autoptr(GByteArray) unchanged = read_bytes(filename);
	g_assert_cmpmem(unchanged->data, unchanged->len,
			removed->data, removed->len);
	g_unlink(filename);
}

static void test_id3v1_written_when_v2_disabled(void)
{
	g_autofree char *filename = g_build_filename(g_get_tmp_dir(), "xmms-id3edit-v2off-XXXXXX", NULL);
	const guint8 old_title[] = { 3, 'o', 'l', 'd' };
	g_autoptr(GByteArray) frames = g_byte_array_new();
	Id3EditFields fields = {
		.title = "Title", .artist = "Artist", .album = "Album",
		.comment = "Comment", .year = "2025", .track = "1",
		.genre = 9,
	};
	struct FrameView frame;

	append_frame(frames, "TIT2", old_title, sizeof (old_title), 4);
	g_autoptr(GByteArray) input =
		build_file(4, frames, sample_audio, sizeof (sample_audio));
	create_fixture(filename, input);
	g_assert_null(id3_edit_save(filename, &fields, FALSE));
	g_autoptr(GByteArray) output = read_bytes(filename);
	const guint8 *tag = output->data + output->len - 128;

	g_assert_cmpuint(output->len, ==, input->len + 128);
	g_assert_cmpmem(output->data, input->len,
			input->data, input->len);
	gboolean has_title = find_frame(output, "TIT2", 4, &frame);
	g_assert_true(has_title);
	g_autofree gchar *old = decode_text(frame.payload, frame.size);
	g_assert_cmpstr(old, ==, "old");
	g_assert_cmpmem(tag, 3, "TAG", 3);
	assert_v1_field(tag, 3, 30, fields.title);
	g_unlink(filename);
}

static void test_failed_writes_leave_file_unchanged(void)
{
	g_autofree char *filename = g_build_filename(g_get_tmp_dir(), "xmms-id3edit-fail-XXXXXX", NULL);
	const guint8 old_title[] = { 3, 'o', 'l', 'd' };
	g_autoptr(GByteArray) frames = g_byte_array_new();
	Id3EditFields fields = {
		.title = "Title", .artist = "Artist", .album = "Album",
		.comment = "Comment", .year = "2025", .track = "1",
		.genre = 9,
	};
	gboolean found = FALSE;
	char *error = NULL;

	append_frame(frames, "TIT2", old_title, sizeof (old_title), 4);
	g_autoptr(GByteArray) input =
		build_file(4, frames, sample_audio, sizeof (sample_audio));
	create_fixture(filename, input);
	fields.title = "\377\376";
	g_assert_false(id3_edit_v2_write(filename, &fields, &found, &error));
	g_assert_nonnull(error);
	g_clear_pointer(&error, g_free);
	g_autoptr(GByteArray) unchanged = read_bytes(filename);
	g_assert_cmpmem(unchanged->data, unchanged->len, input->data, input->len);

	const guint8 truncated[] = {
		'I', 'D', '3', 3, 0, 0, 0x7f, 0x7f, 0x7f, 0x7f,
		'T', 'I', 'T', '2', 0, 0, 0, 4, 0, 0, 0, 'x'
	};
	g_autoptr(GByteArray) corrupt = g_byte_array_new();

	g_byte_array_append(corrupt, truncated, sizeof (truncated));
	create_fixture(filename, corrupt);
	fields.title = "Title";
	g_assert_false(id3_edit_v2_write(filename, &fields, &found, &error));
	g_assert_nonnull(error);
	g_clear_pointer(&error, g_free);
	g_autoptr(GByteArray) after_corrupt = read_bytes(filename);
	g_assert_cmpmem(after_corrupt->data, after_corrupt->len,
			corrupt->data, corrupt->len);

	g_autoptr(GByteArray) untagged = g_byte_array_new();
	g_byte_array_append(untagged, sample_audio, sizeof (sample_audio));
	create_fixture(filename, untagged);
	g_autofree char *long_title = g_strnfill(31, 'L');
	fields.title = long_title;
	char *long_error = id3_edit_save(filename, &fields, TRUE);
	g_assert_nonnull(long_error);
	g_free(long_error);
	g_autoptr(GByteArray) after_long = read_bytes(filename);
	g_assert_cmpmem(after_long->data, after_long->len,
			untagged->data, untagged->len);
	g_autofree char *missing = g_build_filename(g_get_tmp_dir(),
		"xmms-id3edit-no-such-dir", "file.mp3", NULL);
	fields.title = "Title";
	error = id3_edit_v1_write(missing, &fields);
	g_assert_nonnull(error);
	g_free(error);
	gboolean exists = g_file_test(missing, G_FILE_TEST_EXISTS);
	g_assert_false(exists);
	g_unlink(filename);
}

int main(int argc, char **argv)
{
	g_test_init(&argc, &argv, NULL);
	g_test_add_func("/id3-edit/id3v23-round-trip", test_id3v23_round_trip);
	g_test_add_func("/id3-edit/id3v24-round-trip", test_id3v24_round_trip);
	g_test_add_func("/id3-edit/id3v1-fallback-update-remove", test_id3v1_fallback_update_remove);
	g_test_add_func("/id3-edit/id3v1-when-v2-disabled", test_id3v1_written_when_v2_disabled);
	g_test_add_func("/id3-edit/failed-writes-safe", test_failed_writes_leave_file_unchanged);
	return g_test_run();
}
