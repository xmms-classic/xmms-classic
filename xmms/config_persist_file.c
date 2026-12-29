/*
 * XMMS - Cross-platform multimedia player
 * Copyright (C) 2026 XMMS Classic contributors
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 2 of the License, or
 * (at your option) any later version.
 */
#include "config_persist.h"
#include "libxmms/configfile.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

static gboolean default_target_mode(gpointer data, const gchar *filename,
				    guint *mode)
{
	struct stat st;

	(void) data;
	if (stat(filename, &st) == 0)
	{
		*mode = S_ISREG(st.st_mode) ? (st.st_mode & 07777) : 0644;
		return TRUE;
	}
	if (errno == ENOENT)
	{
		gchar *contents = NULL;
		guint mask = 022;

		if (g_file_get_contents("/proc/self/status", &contents,
					NULL, NULL))
		{
			const gchar *line = strstr(contents, "Umask:");

			if (line)
			{
				guint parsed = 0;

				if (sscanf(line, "Umask:%o", &parsed) == 1)
					mask = parsed;
			}
			g_free(contents);
		}
		*mode = 0666 & ~mask;
		return TRUE;
	}
	return FALSE;
}

static gint default_create_temp(gpointer data, const gchar *filename,
				gchar **temp_path)
{
	gchar *temp;
	gint fd;

	(void) data;
	temp = g_strdup_printf("%s.XXXXXX", filename);
	fd = g_mkstemp_full(temp, O_WRONLY | O_CLOEXEC, 0600);
	if (fd < 0)
	{
		gint saved = errno;

		g_free(temp);
		errno = saved;
		return -1;
	}
	*temp_path = temp;
	return fd;
}

static gboolean default_chmod_fd(gpointer data, gint fd, guint mode)
{
	(void) data;
	return fchmod(fd, (mode_t) mode) == 0;
}

static gssize default_write_fd(gpointer data, gint fd, const gchar *buffer,
			       gsize length)
{
	(void) data;
	return write(fd, buffer, length);
}

static gboolean default_fsync_fd(gpointer data, gint fd)
{
	(void) data;
	return fsync(fd) == 0;
}

static gboolean default_close_fd(gpointer data, gint fd)
{
	(void) data;
	return close(fd) == 0;
}

static gboolean default_rename_path(gpointer data, const gchar *from,
				    const gchar *to)
{
	(void) data;
	return rename(from, to) == 0;
}

static gboolean default_fsync_parent(gpointer data, const gchar *filename)
{
	gchar *dir;
	gint fd;
	gint saved;
	gboolean ok;

	(void) data;
	dir = g_path_get_dirname(filename);
	fd = open(dir, O_RDONLY | O_CLOEXEC);
	g_free(dir);
	if (fd < 0)
		return FALSE;
	ok = fsync(fd) == 0;
	saved = errno;
	if (close(fd) != 0 && ok)
	{
		ok = FALSE;
		saved = errno;
	}
	errno = saved;
	return ok;
}

static void default_remove_path(gpointer data, const gchar *path)
{
	(void) data;
	unlink(path);
}

static gboolean default_resolve_target(gpointer data, const gchar *filename,
				       gchar **resolved)
{
	gchar *current = g_strdup(filename);
	guint depth;

	(void) data;
	for (depth = 0; depth < 40; depth++)
	{
		struct stat st;
		gsize size = 256;
		gchar *link;
		gchar *next;
		ssize_t got;

		if (lstat(current, &st) != 0 || !S_ISLNK(st.st_mode))
		{
			*resolved = current;
			return TRUE;
		}
		link = g_malloc(size);
		for (;;)
		{
			got = readlink(current, link, size - 1);
			if (got < 0)
			{
				g_free(link);
				g_free(current);
				return FALSE;
			}
			if ((gsize) got < size - 1)
			{
				link[got] = '\0';
				break;
			}
			size *= 2;
			link = g_realloc(link, size);
		}
		if (g_path_is_absolute(link))
			next = g_strdup(link);
		else
		{
			gchar *dir = g_path_get_dirname(current);

			next = g_build_filename(dir, link, NULL);
			g_free(dir);
		}
		g_free(link);
		g_free(current);
		current = next;
	}
	g_free(current);
	errno = ELOOP;
	return FALSE;
}

static void default_lock(gpointer data)
{
	(void) data;
	xmms_cfg_lock_file();
}

static void default_unlock(gpointer data)
{
	(void) data;
	xmms_cfg_unlock_file();
}

static _Thread_local gint lock_dir_fd = -1;

static void default_lock_target(gpointer data, const gchar *filename)
{
	gchar *dir;

	(void) data;
	dir = g_path_get_dirname(filename);
	lock_dir_fd = open(dir, O_RDONLY | O_CLOEXEC);
	g_free(dir);
	if (lock_dir_fd >= 0 && flock(lock_dir_fd, LOCK_EX) != 0)
	{
		close(lock_dir_fd);
		lock_dir_fd = -1;
	}
	xmms_cfg_lock_file();
}

static void default_unlock_target(gpointer data, const gchar *filename)
{
	(void) data;
	(void) filename;
	xmms_cfg_unlock_file();
	if (lock_dir_fd >= 0)
	{
		flock(lock_dir_fd, LOCK_UN);
		close(lock_dir_fd);
		lock_dir_fd = -1;
	}
}

static const ConfigPersistFileOps default_ops = {
	.target_mode = default_target_mode,
	.create_temp = default_create_temp,
	.chmod_fd = default_chmod_fd,
	.write_fd = default_write_fd,
	.fsync_fd = default_fsync_fd,
	.close_fd = default_close_fd,
	.rename_path = default_rename_path,
	.fsync_parent = default_fsync_parent,
	.remove_path = default_remove_path,
	.resolve_target = default_resolve_target,
	.lock = default_lock,
	.unlock = default_unlock,
	.lock_target = default_lock_target,
	.unlock_target = default_unlock_target,
};

const ConfigPersistFileOps *config_persist_default_file_ops(void)
{
	return &default_ops;
}
