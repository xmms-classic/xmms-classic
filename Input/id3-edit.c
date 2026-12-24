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

gboolean id3_edit_v1_fits(const char *text, size_t length)
{
	return strlen(field_text(text)) <= length;
}

char *id3_edit_v1_write(const char *filename, const Id3EditFields *fields)
{
	struct id3v1_raw_tag tag;
	struct stat st;
	off_t end;
	int input = -1, output = -1;
	char *temporary = NULL;
	char *error = NULL;
	int track;
	int genre;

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
		end -= (off_t)sizeof (tag);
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
		0xff : fields->genre;
	if (genre < 0 || genre > 0xff)
		genre = 0xff;
	tag.genre = genre;
	if (lseek(input, 0, SEEK_SET) == -1)
	{
		error = g_strdup_printf(_("Unable to open file: %s"),
					strerror(errno));
		goto done;
	}
	temporary = g_strdup_printf("%s.XXXXXX", filename);
	output = g_mkstemp(temporary);
	if (output == -1 || fchmod(output, st.st_mode & 0777) == -1 ||
	    !copy_exact(input, output, end) ||
	    !write_all(output, &tag, sizeof (tag)) || fsync(output) == -1)
	{
		error = g_strdup_printf(_("Unable to write to file: %s"),
					strerror(errno));
		goto done;
	}
	if (close(output) == -1)
	{
		output = -1;
		error = g_strdup_printf(_("Unable to write to file: %s"),
					strerror(errno));
		goto done;
	}
	output = -1;
	if (g_rename(temporary, filename) == -1)
	{
		error = g_strdup_printf(_("Unable to write to file: %s"),
					strerror(errno));
		goto done;
	}
done:
	if (input != -1)
		close(input);
	if (output != -1)
		close(output);
	if (error && temporary)
		g_unlink(temporary);
	g_free(temporary);
	return error;
}

char *id3_edit_v1_remove(const char *filename)
{
	struct id3v1_raw_tag tag;
	struct stat st;
	int input = -1, output = -1;
	char *temporary = NULL;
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
	if (lseek(input, 0, SEEK_SET) == -1)
	{
		error = g_strdup_printf(_("Unable to open file: %s"),
					strerror(errno));
		goto done;
	}
	temporary = g_strdup_printf("%s.XXXXXX", filename);
	output = g_mkstemp(temporary);
	if (output == -1 || fchmod(output, st.st_mode & 0777) == -1 ||
	    !copy_exact(input, output, length) || fsync(output) == -1)
	{
		error = g_strdup_printf(_("Unable to truncate file: %s"),
					strerror(errno));
		goto done;
	}
	if (close(output) == -1)
	{
		output = -1;
		error = g_strdup_printf(_("Unable to truncate file: %s"),
					strerror(errno));
		goto done;
	}
	output = -1;
	if (g_rename(temporary, filename) == -1)
	{
		error = g_strdup_printf(_("Unable to truncate file: %s"),
					strerror(errno));
		goto done;
	}

done:
	if (input != -1)
		close(input);
	if (output != -1)
		close(output);
	if (error && temporary)
		g_unlink(temporary);
	g_free(temporary);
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
