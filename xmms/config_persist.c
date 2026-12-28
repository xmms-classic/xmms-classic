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

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct
{
	gchar *filename;
	gpointer snapshot;
	guint64 generation;
}
ConfigPersistJob;

struct ConfigPersistWriter
{
	const ConfigPersistFileOps *ops;
	gpointer ops_data;
	ConfigPersistSerializeFunc serialize;
	ConfigPersistFreeFunc free_snapshot;
	GMutex lock;
	GCond cond;
	GThread *thread;
	ConfigPersistJob *queued;
	guint64 generation;
	gboolean writing;
	gboolean blocked;
	gboolean stop;
	gboolean last_ok;
	gchar *last_error;
};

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
		*mode = 0644;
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
};

const ConfigPersistFileOps *config_persist_default_file_ops(void)
{
	return &default_ops;
}

static gboolean persist_write_atomic(ConfigPersistWriter *writer,
				     const gchar *filename,
				     const gchar *buffer, gsize length,
				     gchar **error)
{
	guint mode = 0644;
	gchar *temp = NULL;
	gint fd = -1;
	const gchar *cursor = buffer;
	gsize remaining = length;
	const gchar *failed_op = NULL;
	gint failed_errno = 0;
	gboolean renamed = FALSE;

	if (!writer->ops->target_mode(writer->ops_data, filename, &mode))
	{
		failed_op = "stat";
		failed_errno = errno;
		goto fail;
	}
	fd = writer->ops->create_temp(writer->ops_data, filename, &temp);
	if (fd < 0)
	{
		failed_op = "temp";
		failed_errno = errno;
		goto fail;
	}
	if (!writer->ops->chmod_fd(writer->ops_data, fd, mode))
	{
		failed_op = "chmod";
		failed_errno = errno;
		goto fail;
	}
	while (remaining > 0)
	{
		gssize written = writer->ops->write_fd(writer->ops_data, fd,
						       cursor, remaining);

		if (written < 0)
		{
			if (errno == EINTR)
				continue;
			failed_op = "write";
			failed_errno = errno;
			goto fail;
		}
		if (written == 0)
		{
			failed_op = "write";
			failed_errno = EIO;
			goto fail;
		}
		cursor += written;
		remaining -= (gsize) written;
	}
	if (!writer->ops->fsync_fd(writer->ops_data, fd))
	{
		failed_op = "fsync";
		failed_errno = errno;
		goto fail;
	}
	if (!writer->ops->close_fd(writer->ops_data, fd))
	{
		fd = -1;
		failed_op = "close";
		failed_errno = errno;
		goto fail;
	}
	fd = -1;
	if (!writer->ops->rename_path(writer->ops_data, temp, filename))
	{
		failed_op = "rename";
		failed_errno = errno;
		goto fail;
	}
	renamed = TRUE;
	if (!writer->ops->fsync_parent(writer->ops_data, filename))
	{
		failed_op = "fsync-parent";
		failed_errno = errno;
		goto fail;
	}
	g_free(temp);
	return TRUE;

fail:
	if (fd >= 0)
		writer->ops->close_fd(writer->ops_data, fd);
	if (temp && !renamed)
		writer->ops->remove_path(writer->ops_data, temp);
	if (error)
		*error = g_strdup_printf("%s: %s", failed_op,
					 g_strerror(failed_errno));
	g_free(temp);
	errno = failed_errno;
	return FALSE;
}

static void persist_job_free(ConfigPersistWriter *writer,
			     ConfigPersistJob *job)
{
	if (!job)
		return;
	if (writer->free_snapshot)
		writer->free_snapshot(job->snapshot);
	g_free(job->filename);
	g_free(job);
}

static gpointer persist_worker(gpointer data)
{
	ConfigPersistWriter *writer = data;

	g_mutex_lock(&writer->lock);
	for (;;)
	{
		ConfigPersistJob *job;
		guint64 generation;
		gchar *buffer;
		gchar *error = NULL;
		gsize length = 0;
		gboolean ok;

		while (!writer->stop &&
		       (!writer->queued || writer->blocked))
			g_cond_wait(&writer->cond, &writer->lock);
		if (writer->stop)
			break;
		job = writer->queued;
		writer->queued = NULL;
		generation = job->generation;
		writer->writing = TRUE;
		g_mutex_unlock(&writer->lock);

		buffer = writer->serialize(job->snapshot, &length);
		if (!buffer)
		{
			ok = FALSE;
			error = g_strdup("serialize: failed");
			errno = EIO;
		}
		else
		{
			ok = persist_write_atomic(writer, job->filename,
						  buffer, length, &error);
			g_free(buffer);
		}

		g_mutex_lock(&writer->lock);
		writer->writing = FALSE;
		writer->last_ok = ok;
		g_free(writer->last_error);
		writer->last_error = error;
		if (ok)
		{
			persist_job_free(writer, job);
		}
		else if (writer->generation == generation &&
			 !writer->queued)
		{
			writer->queued = job;
			writer->blocked = TRUE;
		}
		else
		{
			persist_job_free(writer, job);
		}
		g_cond_broadcast(&writer->cond);
	}
	g_mutex_unlock(&writer->lock);
	return NULL;
}

ConfigPersistWriter *config_persist_writer_new(
	const ConfigPersistFileOps *ops, gpointer ops_data,
	ConfigPersistSerializeFunc serialize,
	ConfigPersistFreeFunc free_snapshot)
{
	ConfigPersistWriter *writer;

	g_return_val_if_fail(ops != NULL, NULL);
	g_return_val_if_fail(serialize != NULL, NULL);
	writer = g_new0(ConfigPersistWriter, 1);
	writer->ops = ops;
	writer->ops_data = ops_data;
	writer->serialize = serialize;
	writer->free_snapshot = free_snapshot;
	writer->last_ok = TRUE;
	g_mutex_init(&writer->lock);
	g_cond_init(&writer->cond);
	writer->thread = g_thread_new("config-persist", persist_worker,
				      writer);
	return writer;
}

void config_persist_writer_free(ConfigPersistWriter *writer)
{
	if (!writer)
		return;
	g_mutex_lock(&writer->lock);
	writer->stop = TRUE;
	g_cond_broadcast(&writer->cond);
	g_mutex_unlock(&writer->lock);
	g_thread_join(writer->thread);
	persist_job_free(writer, writer->queued);
	g_free(writer->last_error);
	g_mutex_clear(&writer->lock);
	g_cond_clear(&writer->cond);
	g_free(writer);
}

void config_persist_writer_submit(ConfigPersistWriter *writer,
				  const gchar *filename, gpointer snapshot)
{
	ConfigPersistJob *job;

	g_return_if_fail(writer != NULL);
	g_return_if_fail(filename != NULL);
	job = g_new0(ConfigPersistJob, 1);
	job->filename = g_strdup(filename);
	job->snapshot = snapshot;
	g_mutex_lock(&writer->lock);
	job->generation = ++writer->generation;
	persist_job_free(writer, writer->queued);
	writer->queued = job;
	writer->blocked = FALSE;
	g_cond_broadcast(&writer->cond);
	g_mutex_unlock(&writer->lock);
}

gboolean config_persist_writer_flush(ConfigPersistWriter *writer)
{
	gboolean ok;

	g_return_val_if_fail(writer != NULL, FALSE);
	g_mutex_lock(&writer->lock);
	if (writer->queued && writer->blocked)
		writer->blocked = FALSE;
	g_cond_broadcast(&writer->cond);
	while (writer->writing || (writer->queued && !writer->blocked))
		g_cond_wait(&writer->cond, &writer->lock);
	ok = writer->last_ok;
	g_mutex_unlock(&writer->lock);
	return ok;
}

gboolean config_persist_writer_pending(ConfigPersistWriter *writer)
{
	gboolean pending;

	g_return_val_if_fail(writer != NULL, FALSE);
	g_mutex_lock(&writer->lock);
	pending = writer->writing || writer->queued != NULL;
	g_mutex_unlock(&writer->lock);
	return pending;
}

gboolean config_persist_writer_writing(ConfigPersistWriter *writer)
{
	gboolean writing;

	g_return_val_if_fail(writer != NULL, FALSE);
	g_mutex_lock(&writer->lock);
	writing = writer->writing;
	g_mutex_unlock(&writer->lock);
	return writing;
}

gboolean config_persist_writer_last_ok(ConfigPersistWriter *writer)
{
	gboolean ok;

	g_return_val_if_fail(writer != NULL, FALSE);
	g_mutex_lock(&writer->lock);
	ok = writer->last_ok;
	g_mutex_unlock(&writer->lock);
	return ok;
}

gchar *config_persist_writer_dup_error(ConfigPersistWriter *writer)
{
	gchar *error;

	g_return_val_if_fail(writer != NULL, NULL);
	g_mutex_lock(&writer->lock);
	error = g_strdup(writer->last_error);
	g_mutex_unlock(&writer->lock);
	return error;
}
