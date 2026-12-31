#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>

#include <glib/gstdio.h>
#include <xmms/i18n.h>

#include "id3-edit.h"

struct id3v1_raw_tag {
	char tag[3];
	char title[30];
	char artist[30];
	char album[30];
	char year[4];
	union {
		struct {
			char comment[30];
		} v1_0;
		struct {
			char comment[28];
			char zero;
			unsigned char track_number;
		} v1_1;
	} u;
	unsigned char genre;
};

static const char *field_text(const char *value)
{
	return value ? value : "";
}

static void id3v1_set_field(char *field, const char *value, size_t length)
{
	size_t value_length = MIN(strlen(value), length);

	memset(field, 0, length);
	memcpy(field, value, value_length);
}

static gchar *id3v1_field_text(const char *field, size_t length)
{
	size_t used = 0;

	while (used < length && field[used])
		used++;
	while (used && field[used - 1] == ' ')
		used--;
	if (!used)
		return NULL;
	gchar *text = g_strndup(field, used);

	if (g_utf8_validate(text, -1, NULL))
		return text;
	gchar *utf8 = g_convert(text, -1, "UTF-8", "ISO-8859-1",
				NULL, NULL, NULL);

	g_free(text);
	return utf8;
}

static gboolean write_all(int fd, const void *buffer, size_t length)
{
	const guint8 *bytes = buffer;

	while (length)
	{
		ssize_t count = write(fd, bytes, length);

		if (count <= 0)
			return FALSE;
		bytes += count;
		length -= count;
	}
	return TRUE;
}

static gboolean copy_exact(int input, int output, off_t length)
{
	guint8 buffer[8192];

	while (length > 0)
	{
		size_t wanted = MIN((off_t)sizeof (buffer), length);
		ssize_t count = read(input, buffer, wanted);

		if (count <= 0 || !write_all(output, buffer, count))
			return FALSE;
		length -= count;
	}
	return TRUE;
}

static char *rewrite_prefix(int input, const char *filename,
			    const struct stat *st, off_t length,
			    const void *suffix, size_t suffix_length,
			    const char *failure)
{
	char *temporary = g_strdup_printf("%s.XXXXXX", filename);
	int output = g_mkstemp(temporary);
	char *error = NULL;

	if (output == -1 || fchmod(output, st->st_mode & 0777) == -1 ||
	    lseek(input, 0, SEEK_SET) == -1 ||
	    !copy_exact(input, output, length) ||
	    (suffix_length &&
	     !write_all(output, suffix, suffix_length)) ||
	    fsync(output) == -1)
	{
		error = g_strdup_printf("%s: %s", failure, strerror(errno));
		goto done;
	}
	if (close(output) == -1)
	{
		output = -1;
		error = g_strdup_printf("%s: %s", failure, strerror(errno));
		goto done;
	}
	output = -1;
	if (g_rename(temporary, filename) == -1)
		error = g_strdup_printf("%s: %s", failure, strerror(errno));
done:
	if (output != -1)
		close(output);
	if (error)
		g_unlink(temporary);
	g_free(temporary);
	return error;
}

gboolean id3_edit_v1_fits(const char *text, size_t length)
{
	return strlen(field_text(text)) <= length;
}

gboolean id3_edit_txxx_comment(const guint8 *payload, size_t size)
{
	return size >= 9 && (payload[0] == 0 || payload[0] == 3) &&
		!g_ascii_strncasecmp((const char *)payload + 1, "comment", 7) &&
		!payload[8];
}

void id3_edit_v1_tag_clear(Id3V1Tag *tag)
{
	if (!tag)
		return;
	g_free(tag->title);
	g_free(tag->artist);
	g_free(tag->album);
	g_free(tag->comment);
	g_free(tag->year);
	memset(tag, 0, sizeof *tag);
}

gboolean id3_edit_v1_read(const char *filename, Id3V1Tag *tag)
{
	struct id3v1_raw_tag raw;
	struct stat st;
	int input;
	gboolean found = FALSE;

	if (!tag)
		return FALSE;
	memset(tag, 0, sizeof *tag);
	tag->genre = -1;
	if (!filename)
		return FALSE;
	input = open(filename, O_RDONLY);
	if (input == -1)
		return FALSE;
	if (fstat(input, &st) == 0 && st.st_size >= (off_t)sizeof (raw) &&
	    lseek(input, st.st_size - (off_t)sizeof (raw), SEEK_SET) != -1 &&
	    read(input, &raw, sizeof (raw)) == sizeof (raw) &&
	    !strncmp(raw.tag, "TAG", 3))
		found = TRUE;
	close(input);
	if (!found)
		return FALSE;
	tag->title = id3v1_field_text(raw.title, sizeof (raw.title));
	tag->artist = id3v1_field_text(raw.artist, sizeof (raw.artist));
	tag->album = id3v1_field_text(raw.album, sizeof (raw.album));
	tag->year = id3v1_field_text(raw.year, sizeof (raw.year));
	if (!raw.u.v1_1.zero && raw.u.v1_1.track_number)
	{
		tag->comment = id3v1_field_text(raw.u.v1_1.comment,
						sizeof (raw.u.v1_1.comment));
		tag->track = raw.u.v1_1.track_number;
	}
	else
		tag->comment = id3v1_field_text(raw.u.v1_0.comment,
						sizeof (raw.u.v1_0.comment));
	tag->genre = raw.genre == 0xff ? -1 : raw.genre;
	return TRUE;
}

char *id3_edit_v1_write(const char *filename, const Id3EditFields *fields)
{
	struct id3v1_raw_tag tag;
	struct stat st;
	off_t end;
	int input = -1;
	char *error = NULL;
	int track;
	int genre;
	gboolean has_tag = FALSE;
	unsigned char old_genre = 0xff;

	input = open(filename, O_RDONLY);
	if (input == -1 || fstat(input, &st) == -1)
	{
		error = g_strdup_printf(_("Unable to open file: %s"),
					strerror(errno));
		goto done;
	}
	end = st.st_size;
	if (end >= (off_t)sizeof (tag) &&
	    lseek(input, end - (off_t)sizeof (tag), SEEK_SET) != -1 &&
	    read(input, &tag, sizeof (tag)) == sizeof (tag) &&
	    !strncmp(tag.tag, "TAG", 3))
	{
		has_tag = TRUE;
		old_genre = tag.genre;
		end -= (off_t)sizeof (tag);
	}
	memset(&tag, 0, sizeof (tag));
	memcpy(tag.tag, "TAG", 3);
	id3v1_set_field(tag.title, field_text(fields->title),
			sizeof (tag.title));
	id3v1_set_field(tag.artist, field_text(fields->artist),
			sizeof (tag.artist));
	id3v1_set_field(tag.album, field_text(fields->album),
			sizeof (tag.album));
	id3v1_set_field(tag.year, field_text(fields->year), sizeof (tag.year));
	track = fields->track ? atoi(fields->track) : 0;
	if (track > 0)
	{
		id3v1_set_field(tag.u.v1_1.comment, field_text(fields->comment),
				sizeof (tag.u.v1_1.comment));
		tag.u.v1_1.zero = 0;
		tag.u.v1_1.track_number = MIN(track, 255);
	}
	else
		id3v1_set_field(tag.u.v1_0.comment, field_text(fields->comment),
				sizeof (tag.u.v1_0.comment));
	genre = fields->genre == ID3_EDIT_GENRE_UNCHANGED ?
		(has_tag ? old_genre : 0xff) : fields->genre;
	if (genre < 0 || genre > 0xff)
		genre = 0xff;
	tag.genre = genre;
	error = rewrite_prefix(input, filename, &st, end, &tag,
			       sizeof (tag), _("Unable to write to file"));
done:
	if (input != -1)
		close(input);
	return error;
}

char *id3_edit_v1_remove(const char *filename)
{
	struct id3v1_raw_tag tag;
	struct stat st;
	int input = -1;
	char *error = NULL;
	off_t length;

	input = open(filename, O_RDONLY);
	if (input == -1 || fstat(input, &st) == -1)
	{
		error = g_strdup_printf(_("Unable to open file: %s"),
					strerror(errno));
		goto done;
	}
	length = st.st_size;
	if (length >= (off_t)sizeof (tag) &&
	    lseek(input, length - (off_t)sizeof (tag), SEEK_SET) != -1 &&
	    read(input, &tag, sizeof (tag)) == sizeof (tag) &&
	    !strncmp(tag.tag, "TAG", 3))
		length -= (off_t)sizeof (tag);
	else
	{
		error = g_strdup(_("No tag to remove!"));
		goto done;
	}
	error = rewrite_prefix(input, filename, &st, length, NULL, 0,
			       _("Unable to truncate file"));
done:
	if (input != -1)
		close(input);
	return error;
}

static gboolean id3v1_fields_fit(const Id3EditFields *fields)
{
	int track = fields->track ? atoi(fields->track) : 0;

	return id3_edit_v1_fits(fields->title, 30) &&
	       id3_edit_v1_fits(fields->artist, 30) &&
	       id3_edit_v1_fits(fields->album, 30) &&
	       id3_edit_v1_fits(fields->year, 4) &&
	       id3_edit_v1_fits(fields->comment, track > 0 ? 28 : 30);
}

char *id3_edit_save(const char *filename, const Id3EditFields *fields,
		    gboolean use_id3v2)
{
	gboolean found = FALSE;
	char *error = NULL;

	if (use_id3v2)
	{
		if (!id3_edit_v2_write(filename, fields, &found, &error))
			return error ? error : g_strdup(_("Couldn't write tag!"));
		if (found)
			return NULL;
	}
	if (!id3v1_fields_fit(fields))
		return g_strdup_printf(
			_("%s\nOne or more fields are too long for an ID3v1 tag."),
			_("Couldn't write tag!"));
	error = id3_edit_v1_write(filename, fields);
	if (error)
	{
		char *message = g_strdup_printf(_("%s\n%s"),
					       _("Couldn't write tag!"),
					       error);
		g_free(error);
		return message;
	}
	return NULL;
}
