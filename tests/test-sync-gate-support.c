/*  XMMS - Cross-platform multimedia player
 *  Copyright (C) 2026 The XMMS Classic Authors
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA 02111-1307, USA.
 */

#include <errno.h>
#include <fcntl.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "test-sync-gate-support.h"

#define SYNC_GATE_BYTES 256
#define SYNC_GATE_ATTEMPTS 5000

gchar *sync_gate_payload(gboolean enlarged)
{
	GString *text = g_string_new("[xmms]\n");
	gchar *value = g_strdup_printf("skin_enlarge=%s\n",
				       enlarged ? "TRUE" : "FALSE");

	g_string_append(text, value);
	g_free(value);
	g_string_append_c(text, '#');
	while (text->len < SYNC_GATE_BYTES - 1)
		g_string_append_c(text, 'x');
	g_string_append_c(text, '\n');
	g_assert_cmpuint(text->len, ==, SYNC_GATE_BYTES);
	return g_string_free(text, FALSE);
}

static gchar *sync_gate_target(const gchar *fifo_path)
{
	gsize base = strlen(fifo_path);
	gsize dir_len;
	gsize extra;
	const gchar *slash;
	gchar *target;

	g_assert_cmpuint(base, <=, SYNC_GATE_BYTES);
	slash = strrchr(fifo_path, '/');
	g_assert_nonnull(slash);
	dir_len = (gsize) (slash - fifo_path) + 1;
	extra = SYNC_GATE_BYTES - base;
	target = g_malloc0(SYNC_GATE_BYTES + 1);
	memcpy(target, fifo_path, dir_len);
	memset(target + dir_len, '/', extra);
	strcpy(target + dir_len + extra, slash + 1);
	g_assert_cmpuint(strlen(target), ==, SYNC_GATE_BYTES);
	return target;
}

void install_sync_gate(const Fixture *f, const gchar *name,
		       gchar **fifo_out)
{
	gchar *fifo = g_build_filename(f->runtime_dir, ".xmms", name, NULL);
	gchar *link_path = g_build_filename(f->runtime_dir, ".xmms",
					    "sync-gate-link", NULL);
	gchar *sync_path = g_build_filename(f->runtime_dir, ".xmms",
					    "config.sync", NULL);
	gchar *target = sync_gate_target(fifo);
	gint status;

	if (g_file_test(fifo, G_FILE_TEST_EXISTS))
		g_remove(fifo);
	status = mkfifo(fifo, 0600);
	g_assert_cmpint(status, ==, 0);
	g_remove(link_path);
	status = symlink(target, link_path);
	g_assert_cmpint(status, ==, 0);
	status = g_rename(link_path, sync_path);
	g_assert_cmpint(status, ==, 0);
	g_free(target);
	g_free(sync_path);
	g_free(link_path);
	*fifo_out = fifo;
}

gint open_sync_gate_writer(const gchar *fifo)
{
	gint attempt;

	for (attempt = 0; attempt < SYNC_GATE_ATTEMPTS; attempt++)
	{
		gint fd = open(fifo, O_WRONLY | O_NONBLOCK | O_CLOEXEC);

		if (fd >= 0)
			return fd;
		g_assert_cmpint(errno, ==, ENXIO);
		g_usleep(1000);
	}
	return -1;
}

void write_sync_gate(gint fd, const gchar *payload)
{
	gsize length = SYNC_GATE_BYTES;

	while (length > 0)
	{
		ssize_t written = write(fd, payload, length);

		g_assert_cmpint(written, >, 0);
		payload += written;
		length -= (gsize) written;
	}
}
