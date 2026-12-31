#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <errno.h>
#include <glib/gstdio.h>
#include "id3-edit.h"
#define ID3V2_HEADER_SIZE 10
#define ID3V2_FRAME_HEADER_SIZE 10
#define ID3V2_ENCODING_UTF16 1
#define ID3V2_ENCODING_UTF8 3
#define ID3V2_FOOTER_SIZE 10
#define ID3V2_FOOTER_FLAG 0x10
#define ID3V2_MAX_TAG_SIZE 0x0fffffff
#define ID3V2_VERSION_3 3
#define ID3V2_VERSION_4 4
enum id3v2_field {
	FIELD_TITLE,
	FIELD_ARTIST,
	FIELD_ALBUM,
	FIELD_COMMENT,
	FIELD_YEAR,
	FIELD_TRACK,
	FIELD_GENRE,
	FIELD_COUNT
};
struct id3v2_rewrite {
	guint version;
	const char *text[FIELD_COUNT];
	int genre;
	guint8 *frame[FIELD_COUNT];
	size_t frame_length[FIELD_COUNT];
	gboolean edited[FIELD_COUNT];
	gboolean emitted[FIELD_COUNT];
};
static guint32 id3v2_get_syncsafe_size(const guint8 *bytes)
{
	return ((guint32)(bytes[0] & 0x7f) << 21) |
	       ((guint32)(bytes[1] & 0x7f) << 14) |
	       ((guint32)(bytes[2] & 0x7f) << 7) |
	       (bytes[3] & 0x7f);
}
static void id3v2_set_syncsafe_size(guint8 *bytes, guint32 size)
{
	bytes[0] = (size >> 21) & 0x7f;
	bytes[1] = (size >> 14) & 0x7f;
	bytes[2] = (size >> 7) & 0x7f;
	bytes[3] = size & 0x7f;
}
static gboolean id3v2_valid_syncsafe_size(const guint8 *bytes)
{
	return !(bytes[0] & 0x80) && !(bytes[1] & 0x80) &&
	       !(bytes[2] & 0x80) && !(bytes[3] & 0x80);
}
static guint32 id3v2_get_big_endian_size(const guint8 *bytes)
{
	return (guint32) bytes[0] << 24 | (guint32) bytes[1] << 16 |
	       (guint32) bytes[2] << 8 | bytes[3];
}
static void id3v2_set_big_endian_size(guint8 *bytes, guint32 size)
{
	bytes[0] = (size >> 24) & 0xff;
	bytes[1] = (size >> 16) & 0xff;
	bytes[2] = (size >> 8) & 0xff;
	bytes[3] = size & 0xff;
}
static gboolean id3v2_read_all(int fd, void *buffer, size_t length)
{
	guint8 *bytes = buffer;
	ssize_t count;
	while (length)
	{
		count = read(fd, bytes, length);
		if (count <= 0)
			return FALSE;
		bytes += count;
		length -= count;
	}
	return TRUE;
}
static gboolean id3v2_write_all(int fd, const void *buffer, size_t length)
{
	const guint8 *bytes = buffer;
	ssize_t count;
	while (length)
	{
		count = write(fd, bytes, length);
		if (count <= 0)
			return FALSE;
		bytes += count;
		length -= count;
	}
	return TRUE;
}
static gboolean id3v2_copy_all(int input, int output)
{
	guint8 buffer[8192];
	ssize_t count;
	while ((count = read(input, buffer, sizeof (buffer))) > 0)
		if (!id3v2_write_all(output, buffer, count))
			return FALSE;
	return count == 0;
}
static gboolean id3v2_frame_id_is_valid(const guint8 *id)
{
	int i;
	for (i = 0; i < 4; i++)
		if (!g_ascii_isupper(id[i]) && !g_ascii_isdigit(id[i]))
			return FALSE;
	return TRUE;
}
static gboolean id3v2_header_is_supported(const guint8 *header)
{
	if (header[4] != 0 || !id3v2_valid_syncsafe_size(header + 6))
		return FALSE;
	if (header[3] == ID3V2_VERSION_3)
		return header[5] == 0;
	if (header[3] == ID3V2_VERSION_4)
		return header[5] == 0 || header[5] == ID3V2_FOOTER_FLAG;
	return FALSE;
}
static gboolean id3v2_get_frame_size(const guint8 *bytes, guint version,
				     guint32 *size)
{
	if (version == ID3V2_VERSION_4)
	{
		if (!id3v2_valid_syncsafe_size(bytes))
			return FALSE;
		*size = id3v2_get_syncsafe_size(bytes);
	}
	else
		*size = id3v2_get_big_endian_size(bytes);
	return TRUE;
}
static guint8 *id3v2_build_frame(const char *id, const guint8 *payload,
				 size_t payload_length, guint version,
				 size_t *length)
{
	guint8 *frame;
	if (payload_length > ID3V2_MAX_TAG_SIZE - ID3V2_FRAME_HEADER_SIZE)
		return NULL;
	*length = ID3V2_FRAME_HEADER_SIZE + payload_length;
	frame = g_malloc0(*length);
	memcpy(frame, id, 4);
	if (version == ID3V2_VERSION_4)
		id3v2_set_syncsafe_size(frame + 4, payload_length);
	else
		id3v2_set_big_endian_size(frame + 4, payload_length);
	memcpy(frame + ID3V2_FRAME_HEADER_SIZE, payload, payload_length);
	return frame;
}
static guint8 *id3v2_encode(const char *text, gboolean utf16, size_t *length)
{
	guint8 *payload;
	if (!utf16)
	{
		size_t text_length = strlen(text);
		if (!g_utf8_validate(text, -1, NULL) ||
		    text_length > ID3V2_MAX_TAG_SIZE - ID3V2_FRAME_HEADER_SIZE - 64)
			return NULL;
		*length = text_length + 2;
		payload = g_malloc0(*length);
		payload[0] = ID3V2_ENCODING_UTF8;
		memcpy(payload + 1, text, text_length);
		return payload;
	}
	else
	{
		GError *error = NULL;
		gunichar2 *units;
		glong count, i;
		guint16 unit;
		units = g_utf8_to_utf16(text, -1, NULL, &count, &error);
		if (!units)
		{
			if (error)
				g_error_free(error);
			return NULL;
		}
		if ((gsize) count > (ID3V2_MAX_TAG_SIZE -
				     ID3V2_FRAME_HEADER_SIZE - 64) / 2)
		{
			g_free(units);
			return NULL;
		}
		*length = 1 + 2 + (count + 1) * 2;
		payload = g_malloc0(*length);
		payload[0] = ID3V2_ENCODING_UTF16;
		payload[1] = 0xfe;
		payload[2] = 0xff;
		for (i = 0; i <= count; i++)
		{
			unit = GUINT16_TO_BE(units[i]);
			memcpy(payload + 3 + i * 2, &unit, sizeof (unit));
		}
		g_free(units);
		return payload;
	}
}
static guint8 *id3v2_text_frame(const char *id, const char *text,
				guint version, size_t *length)
{
	size_t payload_length;
	guint8 *payload, *frame;
	payload = id3v2_encode(text, version == ID3V2_VERSION_3,
			       &payload_length);
	if (!payload)
		return NULL;
	frame = id3v2_build_frame(id, payload, payload_length, version, length);
	g_free(payload);
	return frame;
}
static guint8 *id3v2_comment_frame(const char *comment, guint version,
				   size_t *length)
{
	size_t payload_length, offset;
	guint8 *text, *payload, *frame;
	gboolean utf16 = version == ID3V2_VERSION_3;
	text = id3v2_encode(comment, utf16, &payload_length);
	if (!text)
		return NULL;
	offset = utf16 ? 6 : 5;
	payload = g_malloc0(offset + payload_length - 1);
	payload[0] = text[0];
	memcpy(payload + 1, "eng", 3);
	memcpy(payload + offset, text + 1, payload_length - 1);
	frame = id3v2_build_frame("COMM", payload, offset + payload_length - 1,
				  version, length);
	g_free(payload);
	g_free(text);
	return frame;
}
static int id3v2_field_for_frame(const guint8 *id)
{
	if (!memcmp(id, "TIT2", 4))
		return FIELD_TITLE;
	if (!memcmp(id, "TPE1", 4))
		return FIELD_ARTIST;
	if (!memcmp(id, "TALB", 4))
		return FIELD_ALBUM;
	if (!memcmp(id, "COMM", 4))
		return FIELD_COMMENT;
	if (!memcmp(id, "TYER", 4) || !memcmp(id, "TDRC", 4))
		return FIELD_YEAR;
	if (!memcmp(id, "TRCK", 4))
		return FIELD_TRACK;
	if (!memcmp(id, "TCON", 4))
		return FIELD_GENRE;
	return -1;
}

static guint8 *id3v2_build_field_frame(int field, const char *text,
				       guint version, size_t *length)
{
	switch (field)
	{
		case FIELD_TITLE:
			return id3v2_text_frame("TIT2", text, version, length);
		case FIELD_ARTIST:
			return id3v2_text_frame("TPE1", text, version, length);
		case FIELD_ALBUM:
			return id3v2_text_frame("TALB", text, version, length);
		case FIELD_COMMENT:
			return id3v2_comment_frame(text, version, length);
		case FIELD_YEAR:
			return id3v2_text_frame(
				version == ID3V2_VERSION_4 ? "TDRC" : "TYER",
				text, version, length);
		case FIELD_TRACK:
			return id3v2_text_frame("TRCK", text, version, length);
		default:
			return NULL;
	}
}

static gboolean id3v2_prepare_frames(struct id3v2_rewrite *rewrite,
				     char **error)
{
	int field;
	char *genre_text = NULL;
	for (field = 0; field < FIELD_COUNT; field++)
	{
		if (field == FIELD_GENRE || !rewrite->text[field])
			continue;
		rewrite->edited[field] = TRUE;
		if (!rewrite->text[field][0])
			continue;
		rewrite->frame[field] = id3v2_build_field_frame(
			field, rewrite->text[field], rewrite->version,
			&rewrite->frame_length[field]);
		if (!rewrite->frame[field])
		{
			*error = g_strdup("Invalid tag field; the file was not changed.");
			return FALSE;
		}
	}
	if (rewrite->genre != ID3_EDIT_GENRE_UNCHANGED)
	{
		rewrite->edited[FIELD_GENRE] = TRUE;
		if (rewrite->genre >= 0)
		{
			genre_text = g_strdup_printf(
				rewrite->version == ID3V2_VERSION_3 ?
				"(%d)" : "%d", rewrite->genre);
			rewrite->frame[FIELD_GENRE] = id3v2_text_frame(
				"TCON", genre_text, rewrite->version,
				&rewrite->frame_length[FIELD_GENRE]);
			g_free(genre_text);
			if (!rewrite->frame[FIELD_GENRE])
			{
				*error = g_strdup("Invalid tag field; the file was not changed.");
				return FALSE;
			}
		}
	}
	return TRUE;
}

static void id3v2_free_rewrite(struct id3v2_rewrite *rewrite)
{
	int field;
	for (field = 0; field < FIELD_COUNT; field++)
		g_free(rewrite->frame[field]);
}

gboolean id3_edit_v2_write(const char *filename,
			   const Id3EditFields *fields,
			   gboolean *found, char **error)
{
	struct stat st;
	guint8 header[ID3V2_HEADER_SIZE], *data = NULL, *new_data = NULL;
	guint8 footer[ID3V2_FOOTER_SIZE];
	guint32 data_size, new_data_size;
	size_t pos, i;
	int input = -1, output = -1;
	char *temporary = NULL;
	gboolean footer_present, ok = FALSE;
	struct id3v2_rewrite rewrite;
	GByteArray *out = NULL;

	*found = FALSE;
	*error = NULL;
	memset(&rewrite, 0, sizeof (rewrite));
	rewrite.text[FIELD_TITLE] = fields->title;
	rewrite.text[FIELD_ARTIST] = fields->artist;
	rewrite.text[FIELD_ALBUM] = fields->album;
	rewrite.text[FIELD_COMMENT] = fields->comment;
	rewrite.text[FIELD_YEAR] = fields->year;
	rewrite.text[FIELD_TRACK] = fields->track;
	rewrite.genre = fields->genre;

	input = open(filename, O_RDONLY);
	if (input == -1 || fstat(input, &st) == -1 ||
	    !id3v2_read_all(input, header, sizeof (header)))
	{
		*error = g_strdup_printf("Unable to read file: %s",
					 strerror(errno));
		goto done;
	}
	if (memcmp(header, "ID3", 3))
	{
		ok = TRUE;
		goto done;
	}
	*found = TRUE;
	if (!id3v2_header_is_supported(header))
	{
		*error = g_strdup("Unsupported ID3v2 tag; the file was not changed.");
		goto done;
	}
	footer_present = header[3] == ID3V2_VERSION_4 &&
			 header[5] & ID3V2_FOOTER_FLAG;
	data_size = id3v2_get_syncsafe_size(header + 6);
	if (st.st_size < ID3V2_HEADER_SIZE +
	    (footer_present ? ID3V2_FOOTER_SIZE : 0) ||
	    data_size > (guint64) (st.st_size - ID3V2_HEADER_SIZE -
	    (footer_present ? ID3V2_FOOTER_SIZE : 0)))
	{
		*error = g_strdup("Invalid ID3v2 tag; the file was not changed.");
		goto done;
	}
	data = g_malloc(data_size);
	if (!id3v2_read_all(input, data, data_size) ||
	    (footer_present && !id3v2_read_all(input, footer, sizeof (footer))))
	{
		*error = g_strdup("Invalid ID3v2 tag; the file was not changed.");
		goto done;
	}
	rewrite.version = header[3];
	if (!id3v2_prepare_frames(&rewrite, error))
		goto done;

	out = g_byte_array_new();
	pos = 0;
	while (pos < data_size && data[pos])
	{
		guint32 frame_size;
		guint16 flags;
		int field;
		if (data_size - pos < ID3V2_FRAME_HEADER_SIZE ||
		    !id3v2_frame_id_is_valid(data + pos) ||
		    !id3v2_get_frame_size(data + pos + 4, header[3],
					  &frame_size) ||
		    frame_size > data_size - pos - ID3V2_FRAME_HEADER_SIZE)
		{
			*error = g_strdup("Invalid ID3v2 frame layout; the file was not changed.");
			goto done;
		}
		flags = data[pos + 8] << 8 | data[pos + 9];
		field = id3v2_field_for_frame(data + pos);
		if (field < 0 && !memcmp(data + pos, "TXXX", 4) &&
		    id3_edit_txxx_comment(data + pos + ID3V2_FRAME_HEADER_SIZE,
					  frame_size))
			field = FIELD_COMMENT;
		if (field >= 0 && rewrite.edited[field])
		{
			if (flags)
			{
				*error = g_strdup("Invalid ID3v2 frame layout; the file was not changed.");
				goto done;
			}
			if (!rewrite.emitted[field] && rewrite.frame[field])
				g_byte_array_append(out, rewrite.frame[field],
						    rewrite.frame_length[field]);
			rewrite.emitted[field] = TRUE;
		}
		else
			g_byte_array_append(out, data + pos,
					    ID3V2_FRAME_HEADER_SIZE + frame_size);
		pos += ID3V2_FRAME_HEADER_SIZE + frame_size;
	}
	for (i = pos; i < data_size; i++)
	{
		if (data[i])
		{
			*error = g_strdup("Invalid ID3v2 frame layout; the file was not changed.");
			goto done;
		}
	}
	for (i = 0; i < FIELD_COUNT; i++)
		if (rewrite.edited[i] && !rewrite.emitted[i] &&
		    rewrite.frame[i])
			g_byte_array_append(out, rewrite.frame[i],
					    rewrite.frame_length[i]);
	if (pos < data_size)
		g_byte_array_append(out, data + pos, data_size - pos);
	new_data_size = out->len;
	if (new_data_size > ID3V2_MAX_TAG_SIZE)
	{
		*error = g_strdup("Tag is too large; the file was not changed.");
		goto done;
	}
	new_data = g_byte_array_free(out, FALSE);
	out = NULL;
	id3v2_set_syncsafe_size(header + 6, new_data_size);
	if (footer_present)
		id3v2_set_syncsafe_size(footer + 6, new_data_size);
	temporary = g_strdup_printf("%s.XXXXXX", filename);
	output = g_mkstemp(temporary);
	if (output == -1 || fchmod(output, st.st_mode & 0777) == -1 ||
	    !id3v2_write_all(output, header, sizeof (header)) ||
	    !id3v2_write_all(output, new_data, new_data_size) ||
	    (footer_present && !id3v2_write_all(output, footer, sizeof (footer))) ||
	    !id3v2_copy_all(input, output) || fsync(output) == -1)
	{
		*error = g_strdup_printf("Unable to write ID3v2 tag: %s",
					 strerror(errno));
		goto done;
	}
	if (close(output) == -1)
	{
		output = -1;
		*error = g_strdup_printf("Unable to write ID3v2 tag: %s",
					 strerror(errno));
		goto done;
	}
	output = -1;
	if (g_rename(temporary, filename) == -1)
	{
		*error = g_strdup_printf("Unable to write ID3v2 tag: %s",
					 strerror(errno));
		goto done;
	}
	ok = TRUE;

done:
	if (input != -1)
		close(input);
	if (output != -1)
		close(output);
	if (out)
		g_byte_array_free(out, TRUE);
	if (!ok && temporary)
		g_unlink(temporary);
	g_free(temporary);
	id3v2_free_rewrite(&rewrite);
	g_free(new_data);
	g_free(data);
	return ok;
}
