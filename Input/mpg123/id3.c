/*
 *    Copyright (C) 1999, 2001,  Espen Skoglund
 *    Copyright (C) 2000 - 2004  Haavard Kvaalen
 *
 * $Id: id3.c,v 1.14 2004/04/04 16:14:31 havard Exp $
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
 */
#include "config.h"

#include <sys/types.h>
#include <sys/uio.h>
#include <glib.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdio.h>
#include <errno.h>

#include "xmms/i18n.h"

#include "id3.h"
#include "id3_header.h"


static int id3_seek_mem(struct id3_tag *id3, int offset)
{
	if (id3->id3_pos + offset > id3->id3_tagsize ||
	    id3->id3_pos + offset < 0)
	{
		id3_error(id3, "seeking beyond tag boundary");
		return -1;
	}
	id3->s.me.id3_ptr = (char *) id3->s.me.id3_ptr + offset;
	id3->id3_pos += offset;

	return 0;
}


static void *id3_read_mem(struct id3_tag *id3, void *buf, int size)
{
	void *ret = id3->s.me.id3_ptr;

	if (id3->id3_pos + size > id3->id3_tagsize)
		return NULL;

	if (buf != NULL)
	{
		if (size > ID3_FD_BUFSIZE)
			return NULL;
		memcpy(buf, id3->s.me.id3_ptr, size);
	}

	id3->s.me.id3_ptr = (char *) id3->s.me.id3_ptr + size;
	id3->id3_pos += size;

	return ret;
}


static int id3_seek_fd(struct id3_tag *id3, int offset)
{
	if (id3->id3_pos + offset > id3->id3_tagsize ||
	    id3->id3_pos + offset < 0)
		return -1;

	if (lseek(id3->s.fd.id3_fd, offset, SEEK_CUR) == -1)
	{
		id3_error(id3, "seeking beyond tag boundary");
		return -1;
	}
	id3->id3_pos += offset;

	return 0;
}


static void *id3_read_fd(struct id3_tag *id3, void *buf, int size)
{
	int done = 0;

	if (id3->id3_pos + size > id3->id3_tagsize)
		return NULL;

	if (buf == NULL)
	{
		if (size > ID3_FD_BUFSIZE)
			return NULL;
		buf = id3->s.fd.id3_buf;
	}

	while (done < size)
	{
		char *buffer = (char *)buf + done;
		int ret;

		ret = read(id3->s.fd.id3_fd, buffer, size);
		if (ret <= 0)
		{
			id3_error(id3, "read(2) failed");
			return NULL;
		}

		id3->id3_pos += ret;
		done += ret;
	}

	return buf;
}


static int id3_seek_fp(struct id3_tag *id3, int offset)
{
	if (id3->id3_pos + offset > id3->id3_tagsize ||
	    id3->id3_pos + offset < 0)
		return -1;

	if (offset > 0)
	{
		char buf[64];
		int r, remain = offset;

		while (remain > 0)
		{
			int size = MIN(64, remain);
			r = fread(buf, 1, size, id3->s.fp.id3_fp);
			if (r == 0)
			{
				id3_error(id3, "fread() failed");
				return -1;
			}
			remain -= r;
		}
	}
	else
	{
		if (fseek(id3->s.fp.id3_fp, offset, SEEK_CUR) == -1)
		{
			id3_error(id3, "seeking beyond tag boundary");
			return -1;
		}
	}
	id3->id3_pos += offset;

	return 0;
}


static void *id3_read_fp(struct id3_tag *id3, void *buf, int size)
{
	int ret;

	if (id3->id3_pos + size > id3->id3_tagsize)
		size = id3->id3_tagsize - id3->id3_pos;

	if (buf == NULL)
	{
		if (size > ID3_FD_BUFSIZE)
			return NULL;
		buf = id3->s.fd.id3_buf;
	}

	ret = fread(buf, 1, size, id3->s.fp.id3_fp);
	if (ret != size)
	{
		id3_error(id3, "fread() failed");
		return NULL;
	}

	id3->id3_pos += ret;

	return buf;
}


struct id3_tag *id3_open_mem(void *ptr, int flags)
{
	struct id3_tag *id3;

	id3 = g_malloc0(sizeof (struct id3_tag));

	id3->id3_seek = id3_seek_mem;
	id3->id3_read = id3_read_mem;

	id3->id3_oflags = flags;
	id3->id3_type = ID3_TYPE_MEM;
	id3->id3_pos = 0;
	id3->s.me.id3_ptr = ptr;

	if (id3_read_tag(id3) == -1)
	{
		if (~flags & ID3_OPENF_CREATE)
			goto Return_NULL;
		id3_init_tag(id3);
	}

	return id3;

 Return_NULL:
	g_free(id3);
	return NULL;
}


struct id3_tag *id3_open_fd(int fd, int flags)
{
	struct id3_tag *id3;

	id3 = g_malloc0(sizeof(struct id3_tag));

	id3->id3_seek = id3_seek_fd;
	id3->id3_read = id3_read_fd;

	id3->id3_oflags = flags;
	id3->id3_type = ID3_TYPE_FD;
	id3->id3_pos = 0;
	id3->s.fd.id3_fd = fd;

	id3->s.fd.id3_buf = g_malloc(ID3_FD_BUFSIZE);

	if (id3_read_tag(id3) == -1)
	{
		if (~flags & ID3_OPENF_CREATE)
			goto Return_NULL;
		id3_init_tag(id3);
	}

	return id3;

 Return_NULL:
	g_free(id3->s.fd.id3_buf);
	g_free(id3);
	return NULL;
}


struct id3_tag *id3_open_fp(FILE *fp, int flags)
{
	struct id3_tag *id3;

	id3 = g_malloc0(sizeof(struct id3_tag));

	id3->id3_seek = id3_seek_fp;
	id3->id3_read = id3_read_fp;

	id3->id3_oflags = flags;
	id3->id3_type = ID3_TYPE_FP;
	id3->id3_pos = 0;
	id3->s.fp.id3_fp = fp;

	id3->s.fp.id3_buf = g_malloc(ID3_FD_BUFSIZE);

	if (id3_read_tag(id3) == -1)
	{
		if (~flags & ID3_OPENF_CREATE)
			goto Return_NULL;
		id3_init_tag(id3);
	}

	return id3;

 Return_NULL:
	g_free(id3->s.fp.id3_buf);
	g_free(id3);
	return NULL;
}


int id3_close(struct id3_tag *id3)
{
	int ret = 0;

	switch(id3->id3_type)
	{
		case ID3_TYPE_MEM:
			break;
		case ID3_TYPE_FD:
			g_free(id3->s.fd.id3_buf);
			break;
		case ID3_TYPE_FP:
			g_free(id3->s.fp.id3_buf);
			break;
		case ID3_TYPE_NONE:
			id3_error(id3, "unknown ID3 type");
			ret = -1;
	}

	id3_destroy_frames(id3);

	g_free(id3);

	return ret;
}


int id3_alter_file(struct id3_tag *id3)
{
	static guint32 discard_list[] = {
		ID3_ETCO, ID3_EQUA, ID3_MLLT, ID3_POSS, ID3_SYLT,
		ID3_SYTC, ID3_RVAD, ID3_TENC, ID3_TLEN, ID3_TSIZ,
		0
	};
	struct id3_frame *fr;
	guint32 id, i = 0;

	while ((id = discard_list[i++]) != 0)
	{
		while ((fr = id3_get_frame(id3, id, 1)))
			id3_delete_frame(fr);
	}

	return 0;
}


static int safe_write(int fd, void *buf, int size)
{
	int remaining = size;
	char *ptr = buf;
	int r;

	while (remaining > 0)
	{
		if ((r = write(fd, ptr, remaining)) == -1)
			return -1;
		remaining -= r;
		ptr += r;
	}

	return 0;
}


int id3_write_tag(struct id3_tag *id3, int fd)
{
	struct id3_frame *fr;
	GList *node;
	int size = 0;
	char buf[ID3_TAGHDR_SIZE];

	for (node = id3->id3_frame; node != NULL; node = node->next)
	{
		fr = node->data;
		size += fr->fr_size + ID3_FRAMEHDR_SIZE;
	}

	buf[0] = id3->id3_version;
	buf[1] = id3->id3_revision;
	buf[2] = id3->id3_flags;
	ID3_SET_SIZE28(size, buf[3], buf[4], buf[5], buf[6]);

	if (safe_write(fd, "ID3", 3) == -1)
		return -1;
	if (safe_write(fd, buf, ID3_TAGHDR_SIZE) == -1)
		return -1;


	for (node = id3->id3_frame; node != NULL; node = node->next)
	{
		char fhdr[ID3_FRAMEHDR_SIZE];

		fr = node->data;

		fhdr[3] = (fr->fr_size >> 24) & 0xff;
		fhdr[4] = (fr->fr_size >> 16) & 0xff;
		fhdr[5] = (fr->fr_size >> 8) & 0xff;
		fhdr[6] = fr->fr_size & 0xff;
		fhdr[7] = (fr->fr_flags >> 8) & 0xff;
		fhdr[8] = fr->fr_flags & 0xff;

		if (safe_write(fd, fhdr, sizeof(fhdr)) == -1)
			return -1;

		if (safe_write(fd, fr->fr_data, fr->fr_size) == -1)
			return -1;
	}
	return 0;
}

struct id3v1_raw_tag {
	char tag[3];
	char title[30];
	char artist[30];
	char album[30];
	char year[4];
	union {
		struct { char comment[30]; } v1_0;
		struct {
			char comment[28];
			char zero;
			unsigned char track_number;
		} v1_1;
	} u;
	unsigned char genre;
};

static void id3v1_set_field(char *field, const char *value, size_t length)
{
	size_t value_length = MIN(strlen(value), length);
	memset(field, 0, length);
	memcpy(field, value, value_length);
}

char *id3v1_write_tag(const char *filename, const char *title,
		      const char *artist, const char *album, const char *year,
		      const char *comment, int track, int genre)
{
	struct id3v1_raw_tag tag;
	off_t end;
	int fd = open(filename, O_RDWR);

	if (fd == -1)
		return g_strdup_printf(_("Unable to open file: %s"),
				       strerror(errno));
	end = lseek(fd, 0, SEEK_END);
	if (end >= (off_t) sizeof (tag) &&
	    lseek(fd, -(off_t) sizeof (tag), SEEK_END) != -1 &&
	    read(fd, &tag, sizeof (tag)) == sizeof (tag) &&
	    !strncmp(tag.tag, "TAG", 3))
		lseek(fd, -(off_t) sizeof (tag), SEEK_END);
	else
		lseek(fd, end, SEEK_SET);
	memcpy(tag.tag, "TAG", 3);
	id3v1_set_field(tag.title, title, sizeof (tag.title));
	id3v1_set_field(tag.artist, artist, sizeof (tag.artist));
	id3v1_set_field(tag.album, album, sizeof (tag.album));
	id3v1_set_field(tag.year, year, sizeof (tag.year));
	if (track > 0)
	{
		id3v1_set_field(tag.u.v1_1.comment, comment,
				sizeof (tag.u.v1_1.comment));
		tag.u.v1_1.zero = 0;
		tag.u.v1_1.track_number = MIN(track, 255);
	}
	else
		id3v1_set_field(tag.u.v1_0.comment, comment,
				sizeof (tag.u.v1_0.comment));
	tag.genre = genre;
	if (write(fd, &tag, sizeof (tag)) != sizeof (tag))
	{
		char *error = g_strdup_printf(_("Unable to write to file: %s"),
					      strerror(errno));
		close(fd);
		return error;
	}
	close(fd);
	return NULL;
}

char *id3v1_remove_tag(const char *filename)
{
	struct id3v1_raw_tag tag;
	off_t length;
	int fd = open(filename, O_RDWR);

	if (fd == -1)
		return g_strdup_printf(_("Unable to open file: %s"),
				       strerror(errno));
	length = lseek(fd, -(off_t) sizeof (tag), SEEK_END);
	if (length == -1 || read(fd, &tag, sizeof (tag)) != sizeof (tag) ||
	    strncmp(tag.tag, "TAG", 3))
	{
		close(fd);
		return g_strdup(_("No tag to remove!"));
	}
	if (ftruncate(fd, length))
	{
		char *error = g_strdup_printf(_("Unable to truncate file: %s"),
					      strerror(errno));
		close(fd);
		return error;
	}
	close(fd);
	return NULL;
}
